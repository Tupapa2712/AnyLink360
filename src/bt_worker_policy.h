// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// Logica pura del worker Bluetooth (usb_bt_driver.cpp), sin dependencias de
// plataforma para poder probarla en host (tests/host/test_ble_link_maint.cpp).
#include <stdint.h>

static const uint32_t kBtWorkerTickMaxMs = 100u;
static const uint32_t kBtWorkerStatsMs   = 60000u;

// Espera entre vueltas del worker. Es la misma con bt_worker_event=0 (Sleep) y
// con bt_worker_event=1 (timeout del evento).
static inline uint32_t BtWorker_WaitMs(bool streamActive, bool aclBusy, bool hidActive) {
    if (streamActive || aclBusy) return 2u;
    return hidActive ? 4u : 25u;
}

// Tiempo que recibe Tick. Con bt_worker_event=0 (o en el primer Tick, sin
// referencia previa) es el valor fijo de siempre; con 1, el tiempo real
// limitado a 100 ms. La resta unsigned soporta la envoltura del reloj.
static inline uint32_t BtWorker_TickMs(bool eventMode, bool haveLast, uint32_t nowMs,
                                       uint32_t lastMs, uint32_t legacyMs) {
    if (!eventMode || !haveLast) return legacyMs;
    const uint32_t dt = nowMs - lastMs;
    return (dt > kBtWorkerTickMaxMs) ? kBtWorkerTickMaxMs : dt;
}

// Metricas [BT-WORKER] (solo diag_verbose=1). Las usa unicamente el worker.
struct BtWorkerStats {
    bool     active;
    uint32_t startMs;
    uint32_t loops;
    uint32_t packets;
    uint32_t maxUs;
    uint64_t sumUs;
};

struct BtWorkerReport {
    uint32_t loopsPerSec;
    uint32_t packets;
    uint32_t avgUs;
    uint32_t maxUs;
};

static inline void BtWorkerStats_Start(BtWorkerStats& s, uint32_t nowMs) {
    s.active  = true;
    s.startMs = nowMs;
    s.loops   = 0u;
    s.packets = 0u;
    s.maxUs   = 0u;
    s.sumUs   = 0u;
}

// stampUs == 0: paquete encolado con las metricas apagadas; no se cuenta.
static inline void BtWorkerStats_Packet(BtWorkerStats& s, uint32_t stampUs, uint32_t nowUs) {
    if (!s.active || stampUs == 0u) return;
    const uint32_t us = nowUs - stampUs;
    if (us > 0x7FFFFFFFu) return; // reloj de otro nucleo un instante por detras
    ++s.packets;
    s.sumUs += us;
    if (us > s.maxUs) s.maxUs = us;
}

// Una llamada por vuelta. Devuelve true (y abre otra ventana) cada 60 s.
static inline bool BtWorkerStats_Loop(BtWorkerStats& s, bool enabled, uint32_t nowMs,
                                      BtWorkerReport& out) {
    if (!enabled) {
        s.active = false;
        return false;
    }
    if (!s.active) {
        BtWorkerStats_Start(s, nowMs);
        return false;
    }
    ++s.loops;
    const uint32_t elapsed = nowMs - s.startMs;
    if (elapsed < kBtWorkerStatsMs) return false;
    out.loopsPerSec = static_cast<uint32_t>((static_cast<uint64_t>(s.loops) * 1000u) / elapsed);
    out.packets     = s.packets;
    out.avgUs       = (s.packets != 0u) ? static_cast<uint32_t>(s.sumUs / s.packets) : 0u;
    out.maxUs       = s.maxUs;
    BtWorkerStats_Start(s, nowMs);
    return true;
}
