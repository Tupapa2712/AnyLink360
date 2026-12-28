// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// Lineas [DIAG-TITLE] / [DIAG-MEM] (6.0 fase 3, #67 y #68). Logica pura.

#include <stdarg.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

static const uint32_t kDiagMemIntervalMs = 60000u;
static const int kDiagMaxPads = 16;

enum DiagAudioRoute {
    DIAG_AUDIO_BT_A2DP = 1,
    DIAG_AUDIO_BT_HFP  = 2,
    DIAG_AUDIO_USB     = 4,
    DIAG_AUDIO_AMPJACK = 8
};

struct DiagPad {
    const char* transport;  // "USB", "BT", "BLE", "AJ"
    const char* family;
    int      slot;
    bool     connected;
    uint32_t connects;      // conexiones acumuladas del slot
    uint32_t dropped;
    uint32_t errors;
    uint32_t snapshotFails;
    uint32_t reports;       // recibidos desde que se conecto
};

struct DiagSnapshot {
    uint32_t titleId;
    uint32_t audio;         // DiagAudioRoute
    uint32_t kernel;
    bool     usbdDpc;
    bool     memOk;
    uint32_t titleFreeKb;
    uint32_t systemFreeKb;
    uint32_t systemPoolKb;
    int      padCount;
    DiagPad  pads[kDiagMaxPads];
};

// Informes por segundo, en decimas. Al reconectar la cuenta vuelve a empezar.
static inline uint32_t Diag_Rate10(uint32_t before, uint32_t now, uint32_t ms) {
    const uint32_t n = now >= before ? now - before : now;
    return ms == 0u ? 0u : (uint32_t)((uint64_t)n * 10000u / ms);
}

// Cuenta anterior de cada mando, por transporte y slot.
struct DiagRates {
    const char* transport[kDiagMaxPads];
    int         slot[kDiagMaxPads];
    uint32_t    reports[kDiagMaxPads], dropped[kDiagMaxPads], errors[kDiagMaxPads];
    int         count;
    uint32_t    ms;
};

// Ninguna linea con diag_verbose=0; con 1, como mucho una cada 60 s.
struct DiagMemGate {
    bool     have;
    uint32_t lastMs;
};
static inline bool Diag_MemDue(DiagMemGate& g, bool verbose, uint32_t nowMs) {
    if (!verbose) return false;
    if (g.have && (uint32_t)(nowMs - g.lastMs) < kDiagMemIntervalMs) return false;
    g.have = true;
    g.lastMs = nowMs;
    return true;
}

static inline void Diag_Append(char* out, size_t cap, const char* fmt, ...) {
    const size_t used = strlen(out);
    if (used + 1u >= cap) return;
    va_list args;
    va_start(args, fmt);
#ifdef _MSC_VER
    _vsnprintf(out + used, cap - used - 1u, fmt, args);
#else
    vsnprintf(out + used, cap - used - 1u, fmt, args);
#endif
    va_end(args);
    out[cap - 1u] = '\0';
}

static inline void Diag_AudioName(uint32_t route, char* out, size_t cap) {
    static const char* const kNames[4] = { "BT-A2DP", "BT-HFP", "USB", "AmpJack" };
    out[0] = '\0';
    for (int i = 0; i < 4; ++i) {
        if (route & (1u << i)) Diag_Append(out, cap, "%s%s", out[0] ? "+" : "", kNames[i]);
    }
    if (!out[0]) Diag_Append(out, cap, "ninguna");
}

static inline void Diag_AppendMemory(const DiagSnapshot& s, char* out, size_t cap) {
    if (s.memOk) {
        // El plugin no tiene pool propio: su memoria cuenta en la del sistema.
        Diag_Append(out, cap, "libreKB titulo=%u sistema=%u poolSistemaKB=%u",
                    (unsigned)s.titleFreeKb, (unsigned)s.systemFreeKb, (unsigned)s.systemPoolKb);
    } else {
        Diag_Append(out, cap, "memoria=no disponible");
    }
}

static inline void Diag_FormatTitle(const DiagSnapshot& s, char* out, size_t cap) {
    char audio[40];
    Diag_AudioName(s.audio, audio, sizeof(audio));
    out[0] = '\0';
    Diag_Append(out, cap, "[DIAG-TITLE] 0x%08X audio=%s kernel=%u usbd=%s ",
                (unsigned)s.titleId, audio, (unsigned)s.kernel, s.usbdDpc ? "dpc" : "directo");
    Diag_AppendMemory(s, out, cap);
    Diag_Append(out, cap, " | mandos(transporte-slot familia r=reconexiones p=perdidos e=errores s=lecturas fallidas):");
    int n = 0;
    for (int i = 0; i < s.padCount && i < kDiagMaxPads; ++i) {
        const DiagPad& p = s.pads[i];
        Diag_Append(out, cap, " %s%d %s r=%u p=%u e=%u s=%u;", p.transport, p.slot,
                    p.connected ? p.family : "-",
                    (unsigned)(p.connects > 0u ? p.connects - 1u : 0u), (unsigned)p.dropped,
                    (unsigned)p.errors, (unsigned)p.snapshotFails);
        ++n;
    }
    if (n == 0) Diag_Append(out, cap, " ninguno");
}

// [DIAG-USB], cada 60 s: ritmo de cada mando y lo que ha fallado desde la linea anterior.
static inline void Diag_FormatUsb(const DiagSnapshot& s, DiagRates& r, uint32_t nowMs, char* out, size_t cap) {
    DiagRates next;
    memset(&next, 0, sizeof(next));
    next.ms = nowMs;
    const uint32_t span = r.ms != 0u ? nowMs - r.ms : 0u;
    out[0] = '\0';
    Diag_Append(out, cap, "[DIAG-USB] %u s, usbd=%s, informes/s:", (unsigned)(span / 1000u), s.usbdDpc ? "dpc" : "directo");
    int shown = 0;
    for (int i = 0; i < s.padCount && i < kDiagMaxPads; ++i) {
        const DiagPad& p = s.pads[i];
        uint32_t was = 0u, dropped = 0u, errors = 0u;
        for (int k = 0; k < r.count; ++k) {
            if (strcmp(r.transport[k], p.transport) != 0 || r.slot[k] != p.slot) continue;
            was = r.reports[k];
            dropped = p.dropped >= r.dropped[k] ? r.dropped[k] : 0u;
            errors = p.errors >= r.errors[k] ? r.errors[k] : 0u;
        }
        next.transport[next.count] = p.transport;
        next.slot[next.count] = p.slot;
        next.reports[next.count] = p.reports;
        next.dropped[next.count] = p.dropped;
        next.errors[next.count++] = p.errors;
        if (!p.connected) continue;
        const uint32_t rate = Diag_Rate10(was, p.reports, span);
        Diag_Append(out, cap, " %s%d=%u.%u (perdidos=%u errores=%u);", p.transport, p.slot, (unsigned)(rate / 10u),
                    (unsigned)(rate % 10u), (unsigned)(p.dropped - dropped), (unsigned)(p.errors - errors));
        ++shown;
    }
    if (shown == 0) Diag_Append(out, cap, " sin mandos");
    r = next;
}

static inline void Diag_FormatMem(const DiagSnapshot& s, char* out, size_t cap) {
    out[0] = '\0';
    Diag_Append(out, cap, "[DIAG-MEM] ");
    Diag_AppendMemory(s, out, cap);
}
