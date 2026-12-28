// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// Reglas puras de tiempo monotono para AmpJack (host-testables).
// La fuente debe ser el Time Base de 64 bits extendido de forma segura a
// partir de los 32 bits bajos fiables (mftb32) o un reloj monotono equivalente;
// nunca KeQuerySystemTime, que puede ajustarse y provocar underflow/adelantos.
#include <stdint.h>

struct AmpJackTimePolicy {
    static const uint64_t kNever = ~static_cast<uint64_t>(0);

    // Diferencia segura sin underflow si el reloj retrocediera.
    static uint64_t SafeElapsedMs(uint64_t nowMs, uint64_t startMs) {
        if (nowMs < startMs) return 0ull;
        return nowMs - startMs;
    }

    // Deadline absoluto con saturacion (sin overflow).
    static uint64_t DeadlineAfter(uint64_t nowMs, uint64_t delayMs) {
        if (nowMs > kNever - delayMs) return kNever;
        return nowMs + delayMs;
    }

    // Temporizador absoluto monotono: vence solo al alcanzar el deadline.
    static bool TimerDue(uint64_t nowMs, uint64_t deadlineMs) {
        if (deadlineMs == 0ull) return false;
        return nowMs >= deadlineMs;
    }

    // Ventana inicial de 20 s para instalar hooks de voz: nunca dispara antes
    // de que hayan transcurrido delayMs desde armMs ni si el reloj retrocede
    // (sin underflow de la resta unsigned).
    static bool VoiceInstallDue(uint64_t nowMs, uint64_t armMs, uint64_t delayMs) {
        if (armMs == 0ull) return false;
        if (nowMs < armMs) return false;
        return (nowMs - armMs) >= delayMs;
    }

    static uint64_t RemainingMs(uint64_t nowMs, uint64_t deadlineMs) {
        if (nowMs >= deadlineMs) return 0ull;
        return deadlineMs - nowMs;
    }

    // Formato seguro de log (segundos.milisegundos) sin underflow.
    static uint32_t LogSeconds(uint64_t elapsedMs) {
        return static_cast<uint32_t>(elapsedMs / 1000ull);
    }
    static uint32_t LogMillis(uint64_t elapsedMs) {
        return static_cast<uint32_t>(elapsedMs % 1000ull);
    }
};

// Modelo puro de extension monotona de 64 bits a partir de muestras de 32 bits
// bajos del Time Base (50 MHz en Xbox 360). Equivale al CAS de 64 bits de
// aj_mftb64(): una muestra mas nueva avanza; una muestra obsoleta de una
// hebra pausada nunca hace retroceder ni incrementa el contador alto.
struct AmpJackTbState {
    uint32_t hi;
    uint32_t lo;
    bool     init;

    static AmpJackTbState Empty() {
        AmpJackTbState s;
        s.hi = 0u;
        s.lo = 0u;
        s.init = false;
        return s;
    }
};

struct AmpJackTbPolicy {
    static uint64_t Extend(uint32_t sampleLo, AmpJackTbState& st) {
        if (!st.init) {
            st.init = true;
            st.hi = 0u;
            st.lo = sampleLo;
            return static_cast<uint64_t>(sampleLo);
        }
        const uint32_t lastLo = st.lo;
        if (sampleLo == lastLo) {
            return (static_cast<uint64_t>(st.hi) << 32) | sampleLo;
        }
        if (sampleLo > lastLo) {
            if ((sampleLo - lastLo) < 0x80000000u) {
                st.lo = sampleLo;
                return (static_cast<uint64_t>(st.hi) << 32) | sampleLo;
            }
            // Muestra obsoleta de la epoca anterior al wrap: devolver estado actual.
            return (static_cast<uint64_t>(st.hi) << 32) | lastLo;
        }
        // sampleLo < lastLo
        if ((lastLo - sampleLo) > 0x80000000u) {
            st.hi += 1u;
            st.lo = sampleLo;
            return (static_cast<uint64_t>(st.hi) << 32) | sampleLo;
        }
        // Muestra obsoleta de solo unos ticks atras: devolver estado actual.
        return (static_cast<uint64_t>(st.hi) << 32) | lastLo;
    }

    // 50 MHz -> milisegundos (redondeo por truncamiento, igual que AnyLink_NowMs).
    static uint64_t TbToMs(uint64_t tb) {
        return tb / 50000ull;
    }
};
