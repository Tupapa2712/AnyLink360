// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// AnyLink 360: unica fuente de tiempo monotono real en milisegundos para el
// plugin (RGH, XeUnshackle, PeerPressure). En Xbox 360 se lee el Time Base
// Register (mftb) de PowerPC, que corre a 50 MHz en todas las consolas y
// kernels retail; se convierte a milisegundos con aritmetica de 64 bits y se
// devuelve el valor de 32 bits (envoltura cada ~49.7 dias; las diferencias se
// calculan siempre con resta unsigned). No depende de KeTimeStampBundle ni de
// ningun simbolo de datos que pueda colisionar con XAPILIB/XBOXKRNL.
#ifdef _XBOX
#include <xtl.h>
static __forceinline unsigned long AnyLink_NowMs() {
    const unsigned __int64 tb = __mftb();
    return static_cast<unsigned long>(tb / 50000ULL);
}
#else
#include <windows.h>
static __forceinline unsigned long AnyLink_NowMs() {
    return static_cast<unsigned long>(GetTickCount());
}
#endif

// Proteccion generica anti-spam para latidos/telemetria: como maximo un
// registro cada minIntervalMs reales, y nunca mas de una vez si el reloj
// estuviera congelado (por ejemplo nowMs == lastMs == 0).
struct AnyLinkHeartbeatGate {
    unsigned long lastMs;
    bool haveLast;
};

static __forceinline bool AnyLinkHeartbeatDue(AnyLinkHeartbeatGate& gate,
                                              unsigned long nowMs,
                                              unsigned long minIntervalMs) {
    if (!gate.haveLast) {
        gate.haveLast = true;
        gate.lastMs = nowMs;
        return true;
    }
    const unsigned long elapsed = static_cast<unsigned long>(nowMs - gate.lastMs);
    if (elapsed >= minIntervalMs) {
        gate.lastMs = nowMs;
        return true;
    }
    return false;
}
