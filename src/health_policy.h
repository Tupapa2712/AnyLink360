// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <stddef.h>
#include <stdio.h>
#include <string.h>

// Latidos de los hilos y archivo de estado que sobrevive a un corte. Logica pura:
// los relojes entran como parametro (32 bits, dan la vuelta cada 49 dias) y el disco
// lo pone health.cpp.

enum HealthThread {
    HT_MAIN = 0, HT_BT, HT_HID, HT_ENET, HT_AMPJACK, HT_AJXAM, HT_HUD, HT_WIFI, HT_LOG,
    HT_COUNT
};

static const unsigned int kHealthStallMs   = 20000u;    // sin latir mas de esto: aviso
static const unsigned int kHealthSaveMs    = 30000u;    // cada cuanto se guarda el estado
static const unsigned int kHealthReportMs  = 300000u;   // linea [SALUD] completa
static const unsigned int kHealthStepChars = 28u;
static const unsigned int kHealthBlock     = 512u;      // dos copias, A y B

static inline const char* Health_ThreadName(int t) {
    static const char* const kNames[HT_COUNT] = {
        "principal", "bluetooth", "mandos-usb", "ethernet", "ampjack", "ampjack-xam",
        "panel", "wifi", "registro"
    };
    return (t >= 0 && t < HT_COUNT) ? kNames[t] : "?";
}

// Lo escribe cada hilo; el texto tiene que ser una constante del plugin.
struct HealthBeat {
    volatile unsigned int on;
    volatile unsigned int lastMs;
    const char* volatile  step;
};

struct HealthRecThread {
    unsigned int on;
    unsigned int lastMs;
    char         step[kHealthStepChars];
};

struct HealthRecord {
    unsigned int    magic;
    unsigned int    seq;
    unsigned int    clean;          // 1 = la consola aviso de que se apagaba
    unsigned int    notify;         // 1 = el aviso de apagado estaba activo
    unsigned int    startMs;
    unsigned int    savedMs;
    char            build[32];
    HealthRecThread t[HT_COUNT];
    unsigned int    sum;
};
static const unsigned int kHealthMagic = 0x414C5331u; // "ALS1"
typedef char assert_health_record_fits[(sizeof(HealthRecord) <= 512u) ? 1 : -1];

static inline unsigned int Health_Sum(const HealthRecord& r) {
    const unsigned char* p = reinterpret_cast<const unsigned char*>(&r);
    unsigned int h = 2166136261u;
    for (size_t i = 0; i < offsetof(HealthRecord, sum); ++i) h = (h ^ p[i]) * 16777619u;
    return h;
}

static inline bool Health_Valid(const HealthRecord& r) {
    return r.magic == kHealthMagic && r.sum == Health_Sum(r);
}

// De las dos copias, la buena mas nueva; -1 si no hay ninguna.
static inline int Health_PickCopy(const HealthRecord& a, const HealthRecord& b) {
    const bool va = Health_Valid(a), vb = Health_Valid(b);
    if (va && vb) return static_cast<int>(b.seq - a.seq) > 0 ? 1 : 0;
    return va ? 0 : (vb ? 1 : -1);
}

// Milisegundos sin latir. El hilo puede latir despues de que se lea el reloj.
static inline unsigned int Health_Age(unsigned int nowMs, unsigned int lastMs) {
    const unsigned int age = nowMs - lastMs;
    return static_cast<int>(age) < 0 ? 0u : age;
}

struct HealthWatch {
    bool stalled[HT_COUNT];

    void Init() { memset(this, 0, sizeof(*this)); }

    // Mascara de los hilos que acaban de callar; en *back, los que vuelven.
    unsigned int Scan(const HealthBeat* b, unsigned int nowMs, unsigned int* back) {
        unsigned int gone = 0u;
        *back = 0u;
        for (int i = 0; i < HT_COUNT; ++i) {
            const bool late = b[i].on != 0u && Health_Age(nowMs, b[i].lastMs) >= kHealthStallMs;
            if (late && !stalled[i]) gone |= 1u << i;
            if (!late && stalled[i]) *back |= 1u << i;
            stalled[i] = late;
        }
        return gone;
    }
};

static inline void Health_Fill(HealthRecord& r, const HealthBeat* b, unsigned int seq, bool clean,
                               bool notify, unsigned int startMs, unsigned int nowMs, const char* build) {
    memset(&r, 0, sizeof(r));
    r.magic = kHealthMagic;
    r.seq = seq;
    r.clean = clean ? 1u : 0u;
    r.notify = notify ? 1u : 0u;
    r.startMs = startMs;
    r.savedMs = nowMs;
    strncpy(r.build, build, sizeof(r.build) - 1u);
    for (int i = 0; i < HT_COUNT; ++i) {
        r.t[i].on = b[i].on;
        r.t[i].lastMs = b[i].lastMs;
        const char* step = b[i].step;
        if (step) strncpy(r.t[i].step, step, kHealthStepChars - 1u);
    }
    r.sum = Health_Sum(r);
}

// Primer hilo que callo, o -1 si todos latian al guardar el estado.
static inline int Health_FirstSilent(const HealthRecord& r) {
    int first = -1;
    unsigned int worst = 0u;
    for (int i = 0; i < HT_COUNT; ++i) {
        if (!r.t[i].on) continue;
        const unsigned int age = Health_Age(r.savedMs, r.t[i].lastMs);
        if (age >= kHealthStallMs && age > worst) {
            worst = age;
            first = i;
        }
    }
    return first;
}

// Lo que se cuenta al arrancar sobre la sesion anterior, sin afirmar de mas: que falte
// la marca de apagado no prueba un bloqueo.
static inline void Health_FormatPrevious(const HealthRecord& r, char* out, size_t cap) {
    const unsigned int secs = (r.savedMs - r.startMs) / 1000u;
    int n;
    const int first = Health_FirstSilent(r);
    if (r.clean) {
        n = _snprintf(out, cap - 1u, "[SALUD] Sesion anterior: apagado ordenado a los %u min %u s (build=%s).",
                      secs / 60u, secs % 60u, r.build);
    } else if (first >= 0) {
        n = _snprintf(out, cap - 1u,
                      "[SALUD] Sesion anterior SIN apagado ordenado: ultimo estado a los %u min %u s. El primer hilo en "
                      "callar fue %s, %u s antes, en '%s' (build=%s).",
                      secs / 60u, secs % 60u, Health_ThreadName(first),
                      Health_Age(r.savedMs, r.t[first].lastMs) / 1000u, r.t[first].step, r.build);
    } else {
        n = _snprintf(out, cap - 1u,
                      "[SALUD] Sesion anterior SIN apagado ordenado: ultimo estado a los %u min %u s, con todos los "
                      "hilos latiendo. Bloqueo de golpe, corte de luz o apagado que no aviso (aviso de apagado %s, "
                      "build=%s).",
                      secs / 60u, secs % 60u, r.notify ? "activo" : "no disponible", r.build);
    }
    if (n < 0 || n >= static_cast<int>(cap)) out[cap - 1u] = '\0';
}

// "principal=40 bluetooth=3 ...": ms desde el ultimo latido de cada hilo en marcha.
static inline void Health_FormatBeats(const HealthBeat* b, unsigned int nowMs, char* out, size_t cap) {
    size_t used = 0;
    out[0] = '\0';
    for (int i = 0; i < HT_COUNT; ++i) {
        if (!b[i].on) continue;
        const int n = _snprintf(out + used, cap - used - 1u, "%s%s=%u", used ? " " : "",
                                Health_ThreadName(i), Health_Age(nowMs, b[i].lastMs));
        if (n <= 0 || used + static_cast<size_t>(n) >= cap - 1u) break;
        used += static_cast<size_t>(n);
    }
    out[cap - 1u] = '\0';
}

// Las cifras del kernel solo valen si encajan con una consola (256 MB a 1 GB).
static inline bool Health_MemPlausible(unsigned int totalPages, unsigned int titleFree,
                                       unsigned int systemFree, unsigned int systemPool) {
    return totalPages >= 0x10000u && totalPages <= 0x40000u && titleFree <= totalPages &&
           systemFree <= totalPages && systemPool <= totalPages;
}

// La memoria interna de la consola (NAND o su equivalente) no se escribe por esto.
static inline bool Health_PathAllowed(const char* dir) {
    if (!dir || dir[0] == '\0') return false;
    if (strstr(dir, "BuiltInMu") != NULL) return false;
    if (_strnicmp(dir, "IntMu", 5) == 0 || _strnicmp(dir, "Flash", 5) == 0 ||
        _strnicmp(dir, "Sfc", 3) == 0 || strstr(dir, "\\Flash") != NULL) return false;
    return true;
}
