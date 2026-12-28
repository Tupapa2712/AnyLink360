// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// Politicas puras A2DP (compartidas con tests host):
// - guard anti HCI_Create_Connection duplicado sobre un MAC con ACL/AVDTP/HID activo;
// - transicion de titulo con silencio SBC valido y RTP/timestamp continuo;
// - telemetria ligera periodica mientras stream=1.
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

static const uint32_t A2DP_TITLE_SILENCE_PAUSE_MS = 4500u;
static const uint32_t A2DP_TELEMETRY_INTERVAL_MS = 5000u;
static const uint32_t A2DP_SBC_SAMPLES_PER_FRAME = 128u;
static const uint32_t A2DP_MAX_SILENCE_FRAMES = 8u;

struct A2dpDuplicateConnectPolicy {
    // Nunca paginar (HCI_Create_Connection) a un MAC que ya tiene ACL/AVDTP o
    // un HID conectado/pendiente: evita cancelar el stream con CancelOrDisconnect.
    static bool ShouldBlock(bool sameActiveAcl, bool samePendingAcl,
                            bool samePendingHid, bool hidConnectedSameMac) {
        return sameActiveAcl || samePendingAcl || samePendingHid || hidConnectedSameMac;
    }
};

struct A2dpTitleTransitionPolicy {
    static bool ShouldStartPause(bool streamActive, bool pauseActive,
                                 uint32_t lastTitle, uint32_t currentTitle) {
        return streamActive && !pauseActive && lastTitle != currentTitle;
    }

    static bool IsPauseActive(uint32_t nowMs, uint32_t pauseUntilMs, bool execLoaded) {
        if (pauseUntilMs == 0u) return false;
        if (static_cast<int32_t>(nowMs - pauseUntilMs) < 0) return true;
        return !execLoaded;
    }

    // Durante la pausa se envia SBC de silencio valido al mismo ritmo: mantiene
    // AVDTP y el RTP/timestamp continuo sin depender de AVDTP SUSPEND del sink.
    static bool UseSilenceSbc(bool inTitlePause) {
        return inTitlePause;
    }

    static uint32_t PacketTimestampDelta(uint32_t encodedFrames) {
        return encodedFrames * A2DP_SBC_SAMPLES_PER_FRAME;
    }
};

struct A2dpTelemetryPolicy {
    static bool IsDue(uint32_t nowMs, uint32_t lastLogMs,
                      uint32_t intervalMs = A2DP_TELEMETRY_INTERVAL_MS) {
        if (lastLogMs == 0u) return true;
        return static_cast<uint32_t>(nowMs - lastLogMs) >= intervalMs;
    }
};

// Audio que puede esperar en el adaptador. Los buffers habituales (4 a 10 paquetes de
// 8 a 19 ms) no llegan al tope; un adaptador que anuncie 64 guardaria mas de un segundo.
static const uint32_t A2DP_MAX_IN_FLIGHT_US = 250000u;
struct A2dpInFlightPolicy {
    static uint32_t MaxPackets(uint32_t packetUs) {
        if (packetUs == 0u) return 0xFFFFu;
        const uint32_t n = A2DP_MAX_IN_FLIGHT_US / packetUs;
        return n < 4u ? 4u : n;
    }
};

// a2dp_adaptive_bitpool=1: si los envios se quedan esperando al adaptador dos ventanas
// seguidas, baja la calidad un paso. No vuelve a subir en la misma conexion: subir y
// bajar se oiria mas que quedarse abajo.
static const uint32_t A2DP_BITPOOL_WINDOW_MS = 5000u;
static const uint32_t A2DP_BITPOOL_STALLS = 50u;    // vueltas esperando por ventana, unos 100 ms
static const uint32_t A2DP_BITPOOL_STEP = 6u;
static const uint32_t A2DP_BITPOOL_FLOOR = 24u;     // por debajo se oye peor que un corte suelto
struct A2dpBitpoolPolicy {
    uint32_t windowMs, stalls;
    int      bad;
    uint8_t  current, floor;

    void Start(uint32_t nowMs, uint8_t negotiated, uint8_t minimum) {
        windowMs = nowMs;
        stalls = 0u;
        bad = 0;
        current = negotiated;
        floor = minimum > A2DP_BITPOOL_FLOOR ? minimum : static_cast<uint8_t>(A2DP_BITPOOL_FLOOR);
    }
    // credStalls: cuenta acumulada desde el inicio. true: hay que usar `current`.
    bool Step(uint32_t nowMs, uint32_t credStalls) {
        if (nowMs - windowMs < A2DP_BITPOOL_WINDOW_MS) return false;
        const uint32_t seen = credStalls - stalls;
        windowMs = nowMs;
        stalls = credStalls;
        bad = seen >= A2DP_BITPOOL_STALLS ? bad + 1 : 0;
        if (bad < 2 || current <= floor) return false;
        bad = 0;
        current = current > floor + A2DP_BITPOOL_STEP ? static_cast<uint8_t>(current - A2DP_BITPOOL_STEP) : floor;
        return true;
    }
};

// Linea [DIAG-A2DP], cada 10 s con diag_verbose=1. Los contadores, los del intervalo.
static const uint32_t A2DP_DIAG_INTERVAL_MS = 10000u;
struct A2dpDiag {
    uint32_t bitpool, negotiated, minimum, mtu, maxAcl, framesPerPacket;
    uint32_t creditsFree, creditsMax;
    uint32_t credStalls, pcmStalls, latencyTrims, driftDrops, failed;   // acumulados
    uint32_t captureFrames, stageShorts, rate;
};
static inline void A2dpDiag_Format(const A2dpDiag& d, const A2dpDiag& before, char* out, size_t cap) {
    const uint32_t rate = d.rate ? d.rate : 48000u;
    const uint32_t flying = d.creditsMax > d.creditsFree ? d.creditsMax - d.creditsFree : 0u;
    const uint32_t capture = d.captureFrames * 1000u / rate;
    const uint32_t stage = d.stageShorts * 500u / rate;
    const uint32_t radio = flying * d.framesPerPacket * A2DP_SBC_SAMPLES_PER_FRAME * 1000u / rate;
    _snprintf(out, cap - 1u, "[DIAG-A2DP] bitpool=%u (negociado=%u minimo=%u) mtu=%u acl=%u tramas=%u creditos=%u/%u | "
              "esperas=%u sinPcm=%u recortes=%u deriva=%u fallos=%u | retraso ms: captura=%u mezcla=%u adaptador=%u total=%u",
              d.bitpool, d.negotiated, d.minimum, d.mtu, d.maxAcl, d.framesPerPacket, d.creditsFree, d.creditsMax,
              d.credStalls - before.credStalls, d.pcmStalls - before.pcmStalls, d.latencyTrims - before.latencyTrims,
              d.driftDrops - before.driftDrops, d.failed - before.failed, capture, stage, radio, capture + stage + radio);
    out[cap - 1u] = '\0';
}
