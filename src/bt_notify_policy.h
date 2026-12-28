// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// Politica pura para el aviso de reconexion del dongle Bluetooth.
//
// Un "episodio" empieza cuando el dongle queda inservible y termina cuando
// vuelve a READY. Dentro de un mismo episodio se muestra como maximo un aviso.
// Ademas hay un cooldown global de 30 s entre avisos de episodios distintos,
// para que un dongle que falla/reconecta varias veces no genere una tormenta
// de toasts. Al volver a READY el episodio se rearma, pero el cooldown sigue
// aplicando (30 s).
#include <stdint.h>

static const uint32_t BT_NOTIFY_MIN_INTERVAL_MS = 30000u;

struct BtNotifyPolicy {
    uint32_t lastNotifyMs;
    bool hasNotified;
    bool episodeNotified;

    BtNotifyPolicy() : lastNotifyMs(0u), hasNotified(false), episodeNotified(false) {}

    void Reset() {
        lastNotifyMs = 0u;
        hasNotified = false;
        episodeNotified = false;
    }

    // El adaptador ha vuelto a READY: el siguiente fallo es un episodio nuevo.
    void OnReady() {
        episodeNotified = false;
    }

    // Devuelve true exactamente una vez por episodio, respetando el cooldown
    // de 30 s entre episodios. El llamador debe haber comprobado que el
    // dongle esta realmente inservible.
    bool ShouldNotify(uint32_t nowMs) {
        if (episodeNotified) return false;
        if (hasNotified && (nowMs - lastNotifyMs) < BT_NOTIFY_MIN_INTERVAL_MS) {
            return false;
        }
        episodeNotified = true;
        hasNotified = true;
        lastNotifyMs = nowMs;
        return true;
    }
};
