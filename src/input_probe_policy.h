// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// #35 (XBGuard): no se sabe que API de entrada lee su menu. Logica pura que
// compara cuantas veces se llaman los hooks que ya existen antes y despues de
// pulsar cruceta abajo + R3. No instala hooks nuevos.
#include <stdint.h>

static const uint16_t kInputProbeCombo = 0x0082u;   // DPAD_DOWN | RIGHT_THUMB
static const uint32_t kInputProbeWindowMs = 10000u;

enum InputProbeCounter {
    INPUT_PROBE_XAM401 = 0,   // XamInputGetState con estado
    INPUT_PROBE_XAM401_NULL,  // XamInputGetState como consulta de conexion
    INPUT_PROBE_KERNEL486,    // XInputdReadState de un pad virtual
    INPUT_PROBE_CAPS,         // XamInputGetCapabilities y Ex
    INPUT_PROBE_COUNTERS
};

struct InputProbe {
    bool     started;
    bool     armed;
    bool     comboDown;
    uint32_t windowStartMs;
    long     windowStart[INPUT_PROBE_COUNTERS];
    long     previous[INPUT_PROBE_COUNTERS];  // ultima ventana completa sin el menu
};

struct InputProbeReport {
    long before[INPUT_PROBE_COUNTERS];
    long after[INPUT_PROBE_COUNTERS];
};

static inline bool InputProbe_ComboHeld(uint16_t buttons) {
    return (buttons & kInputProbeCombo) == kInputProbeCombo;
}

// Se llama desde el hilo principal. Devuelve true cuando hay un informe: "before"
// son las llamadas de la ventana anterior al combo y "after" las de los 10 s
// siguientes a pulsarlo.
static inline bool InputProbe_Step(InputProbe& p, uint32_t nowMs, bool comboHeld,
                                   const long counters[INPUT_PROBE_COUNTERS],
                                   InputProbeReport& out) {
    const bool edge = comboHeld && !p.comboDown;
    p.comboDown = comboHeld;
    if (!p.started) {
        p.started = true;
        p.windowStartMs = nowMs;
        for (int i = 0; i < INPUT_PROBE_COUNTERS; ++i) {
            p.windowStart[i] = counters[i];
            p.previous[i] = 0;
        }
    }
    const bool expired = (nowMs - p.windowStartMs) >= kInputProbeWindowMs;
    if (p.armed) {
        if (!expired) return false;
        for (int i = 0; i < INPUT_PROBE_COUNTERS; ++i) {
            out.before[i] = p.previous[i];
            out.after[i] = counters[i] - p.windowStart[i];
            p.windowStart[i] = counters[i];
        }
        p.armed = false;
        p.windowStartMs = nowMs;
        return true;
    }
    if (edge) {
        // Si la ventana en curso es muy corta se conserva la anterior completa.
        const bool useCurrent = (nowMs - p.windowStartMs) >= kInputProbeWindowMs / 2u;
        for (int i = 0; i < INPUT_PROBE_COUNTERS; ++i) {
            if (useCurrent) p.previous[i] = counters[i] - p.windowStart[i];
            p.windowStart[i] = counters[i];
        }
        p.armed = true;
        p.windowStartMs = nowMs;
    } else if (expired) {
        for (int i = 0; i < INPUT_PROBE_COUNTERS; ++i) {
            p.previous[i] = counters[i] - p.windowStart[i];
            p.windowStart[i] = counters[i];
        }
        p.windowStartMs = nowMs;
    }
    return false;
}
