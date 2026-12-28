// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// Freno por memoria baja: antes de abrir una funcion grande se mira que quepa lo que va
// a pedir mas un margen (mem_guard_kb). Logica pura; la lectura del kernel esta en
// health.cpp.
//
// El margen no es una medida de la consola. Cubre lo que el propio plugin puede pedir
// despues con todo abierto: dos copias de config.ini al guardar (2 x 16 KB), el bloque de
// un informe de dispositivo, el overlay de teclado de un juego, la Guia y el trabajo del
// kernel al cerrar un titulo y cargar otro.

static const unsigned kMemGuardDefaultKb = 512u;
static const unsigned kMemGuardOldKb     = 128u;    // el de antes: config.ini lo guarda siempre
static const unsigned kMemGuardMaxKb     = 1024u;
static const unsigned kMemGuardRetryMs   = 5000u;
static const unsigned kMemGuardChunk     = 65536u;

static inline unsigned MemGuard_ClampKb(int kb) {
    if (kb < 0 || static_cast<unsigned>(kb) == kMemGuardOldKb) return kMemGuardDefaultKb;
    return static_cast<unsigned>(kb) > kMemGuardMaxKb ? kMemGuardMaxKb : static_cast<unsigned>(kb);
}

static inline unsigned MemGuard_TotalKb(unsigned needBytes, unsigned marginKb) {
    return needBytes / 1024u + (needBytes % 1024u != 0u ? 1u : 0u) + marginKb;
}

enum MemGuardAnswer {
    MEMG_OPEN = 0,  // hay sitio, el freno esta apagado o no se sabe
    MEMG_TRY        // el contador dice que no llega: comprobarlo pidiendolo de verdad
};

static inline MemGuardAnswer MemGuard_Ask(bool known, unsigned freeKb, unsigned needBytes, unsigned marginKb) {
    if (marginKb == 0u || needBytes == 0u || !known) return MEMG_OPEN;
    return freeKb >= MemGuard_TotalKb(needBytes, marginKb) ? MEMG_OPEN : MEMG_TRY;
}

// Pide needBytes mas el margen en trozos y lo devuelve enseguida. Solo a IRQL 0 y solo
// cuando el contador va justo: puede haber sitio que el contador no cuenta. Con las
// mismas funciones que usara la reserva de verdad.
typedef void* (*MemGuardAlloc)(unsigned bytes);
typedef void  (*MemGuardFree)(void* p);
static inline bool MemGuard_Probe(unsigned needBytes, unsigned marginKb, MemGuardAlloc take, MemGuardFree give) {
    void* first = NULL;     // cada trozo guarda la direccion del anterior
    const unsigned chunks = MemGuard_TotalKb(needBytes, marginKb) / (kMemGuardChunk / 1024u) + 1u;
    bool ok = true;
    for (unsigned i = 0; i < chunks; ++i) {
        void* const p = take(kMemGuardChunk);
        if (!p) { ok = false; break; }
        *static_cast<void**>(p) = first;
        first = p;
    }
    while (first) {
        void* const before = *static_cast<void**>(first);
        give(first);
        first = before;
    }
    return ok;
}

// Espera de una funcion que no cupo: se vuelve a mirar cada pocos segundos y se avisa
// una vez, hasta que se abre de verdad (Clear) o cambia el adaptador.
struct MemWait {
    bool     waiting;
    bool     told;
    unsigned nextMs;
};

static inline bool MemWait_Due(const MemWait& w, unsigned nowMs) {
    return !w.waiting || static_cast<int>(nowMs - w.nextMs) >= 0;
}

// true la primera vez: toca avisar.
static inline bool MemWait_Failed(MemWait& w, unsigned nowMs) {
    const bool first = !w.told;
    w.waiting = true;
    w.told = true;
    w.nextMs = nowMs + kMemGuardRetryMs;
    return first;
}

// Hay sitio, pero la reserva aun puede fallar: se deja intentar sin olvidar el aviso.
static inline void MemWait_Try(MemWait& w) { w.waiting = false; }
static inline void MemWait_Clear(MemWait& w) { w.waiting = false; w.told = false; w.nextMs = 0u; }
