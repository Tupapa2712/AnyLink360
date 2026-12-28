// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// Politica pura del anillo PCM compartido por los consumidores MEC
// (A2DP, jack DS4 por BT/USB y tap AmpJack). Cada consumidor tiene su propio
// cursor de lectura independiente sobre el mismo writePos monotono: ninguno
// puede vaciar, silenciar ni bloquear a otro.
#include <stdint.h>
#include <stddef.h>

enum AudioReaderId {
    AUDIO_READER_A2DP = 0,
    AUDIO_READER_DS4_BT = 1,
    AUDIO_READER_DS4_USB = 2,
    AUDIO_READER_AMPJACK = 3,
    AUDIO_READER_COUNT = 4
};

struct AudioCapturePolicy {
    static bool IsValidReader(int id) {
        return id >= 0 && id < static_cast<int>(AUDIO_READER_COUNT);
    }

    // Available en shorts desde el cursor del lector hasta writePos.
    static uint32_t Available(uint32_t writePos, uint32_t readPos) {
        return writePos - readPos;
    }

    // El productor escribe siempre en writePos (anillo circular con
    // sobreescritura), por lo que el lector que se atrasa mas alla de la
    // capacidad segura se resincroniza a writePos sin tocar otros cursores.
    static bool ExceededCapacity(uint32_t writePos, uint32_t readPos,
                                 uint32_t safeCapacityShorts) {
        return Available(writePos, readPos) > safeCapacityShorts;
    }

    static uint32_t ToRead(uint32_t writePos, uint32_t readPos, uint32_t wantShorts) {
        const uint32_t wantEven = wantShorts & ~1u;
        if (wantEven == 0u) return 0u;
        const uint32_t avail = Available(writePos, readPos);
        return (avail < wantEven) ? (avail & ~1u) : wantEven;
    }

    static uint32_t BufferedFrames(uint32_t writePos, uint32_t readPos,
                                   uint32_t safeCapacityShorts) {
        if (ExceededCapacity(writePos, readPos, safeCapacityShorts)) return 0u;
        return Available(writePos, readPos) / 2u;
    }

    // La escritura del anillo no depende del resultado del tap AmpJack ni de
    // un cambio de ruta/output mode: con captura activa siempre se escribe.
    static bool ShouldWriteCaptureRing(bool captureActive) {
        return captureActive;
    }
};
