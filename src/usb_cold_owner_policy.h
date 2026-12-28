// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// Propietario atomico unico para operaciones frias/reset USB entre
// BT-COLD/BT-RECOVER (BT) y ENET-COLD (ENET). Universal, sin locks bloqueantes:
// el estado es un entero atomico y la pausa posterior de 1.5 s solo se activa
// si el propietario realmente emitio un reset USB.
#include <stdint.h>

enum UsbColdOwnerId {
    USB_COLD_OWNER_NONE = 0,
    USB_COLD_OWNER_BT   = 1,
    USB_COLD_OWNER_ENET = 2
};

struct UsbColdOwnerPolicy {
    static bool IsValidOwner(int owner) {
        return owner == USB_COLD_OWNER_BT || owner == USB_COLD_OWNER_ENET;
    }

    static bool CanAcquire(int owner, int currentOwner, uint32_t nowMs,
                           bool pauseKnown, uint32_t pauseUntilMs) {
        if (!IsValidOwner(owner)) return false;
        if (currentOwner != USB_COLD_OWNER_NONE) return false;
        if (pauseKnown && static_cast<int32_t>(nowMs - pauseUntilMs) < 0) return false;
        return true;
    }

    // Marca de fin: solo hay pausa si hubo reset USB real. Sin reset (p. ej.
    // ENET-COLD sin adaptador allowlist) no se retiene ni difiere al otro modulo.
    static bool PauseActiveAfterRelease(bool didUsbReset, uint32_t releaseMs,
                                        uint32_t pauseUntilMs) {
        if (!didUsbReset) return false;
        return static_cast<int32_t>(releaseMs - pauseUntilMs) < 0;
    }

    static uint32_t PauseUntilForRelease(bool didUsbReset, uint32_t nowMs,
                                         uint32_t pauseMs) {
        return didUsbReset ? (nowMs + pauseMs) : 0u;
    }

    // Estado visible para cualquier modulo: ocupado si hay propietario activo
    // o si sigue vigente la pausa de 1.5 s posterior a un reset real.
    static bool IsBlocked(int currentOwner, uint32_t nowMs,
                          bool pauseKnown, uint32_t pauseUntilMs) {
        if (currentOwner != USB_COLD_OWNER_NONE) return true;
        if (pauseKnown && static_cast<int32_t>(nowMs - pauseUntilMs) < 0) return true;
        return false;
    }
};
