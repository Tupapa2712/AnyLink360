// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <stdint.h>

// Debounce de config.ini para cambios interactivos (cruceta/stick en la barra
// de volumen): se guarda cuando pasan 800 ms desde el ultimo cambio. Los eventos
// que piden guardado inmediato (link keys, boton Guardar) no se debouncean.
struct ConfigSaveDebouncePolicy {
    static const uint32_t kDebounceMs = 800u;

    static bool Observe(bool newRequest, uint32_t nowMs, uint32_t& lastChangeMs) {
        if (!newRequest) return false;
        lastChangeMs = nowMs;
        return true;
    }

    static bool Due(bool needSaveNow, uint32_t lastChangeMs, uint32_t nowMs) {
        if (needSaveNow) return true;
        if (lastChangeMs == 0u) return false;
        return static_cast<uint32_t>(nowMs - lastChangeMs) >= kDebounceMs;
    }

    static bool HasPending(bool requestSeen, uint32_t lastChangeMs) {
        return requestSeen || lastChangeMs != 0u;
    }
};
