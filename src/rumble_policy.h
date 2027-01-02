// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "bt_chipset_db.h"
#include <string.h>

// Cuando se envia la vibracion y que se hace si el mando no la acepta. Sin XDK:
// el reloj entra por parametro (32 bits, puede dar la vuelta). Ver docs\VIBRACION.md.

enum RumbleVia { RUMBLE_VIA_INT = 0, RUMBLE_VIA_CTRL = 1 };
enum RumbleStepFlags {
    RUMBLE_OPTIONAL = 1, // si falla, se sigue con el paso siguiente
    RUMBLE_FALLBACK = 2  // solo si el paso anterior fallo
};

struct RumbleStep {
    u8  via;
    u8  flags;
    u16 wValue;   // SET_REPORT: 0x0200 | report ID
    u8  len;
    u8  data[64];
};

struct RumblePlan {
    u8 count;
    RumbleStep step[2];
};

struct RumbleIo {
    void* ctx;
    // 1 = encolado, 0 = el endpoint esta ocupado por otro envio, -1 = no se pudo.
    int  (*submit)(void* ctx, const RumbleStep& st);
    // 0 = sin terminar, 1 = entregado, -1 = fallo.
    int  (*poll)(void* ctx, u8 via);
    void (*cancel)(void* ctx, u8 via);
};

struct RumbleTiming {
    u16 gapMs;       // minimo entre envios
    u16 refreshMs;   // reenvio mientras vibra
    u8  strictGap;   // el minimo vale tambien para la parada
    u8  onlyIfAsked; // no mandar nada hasta que el juego pida vibracion
};

// Intensidad elegida en el Manager (0..200 %), sin pasar del maximo del motor.
static inline u16 Rumble_Scale(u16 v, u8 percent) {
    const u32 r = static_cast<u32>(v) * percent / 100u;
    return static_cast<u16>(r > 65535u ? 65535u : r);
}

// Un mando USB. Nunca espera: cada llamada avanza lo que se pueda y vuelve.
struct UsbRumble {
    enum { kIdle = 0, kSubmit, kFlight };
    enum { kStepIntMs = 150, kStepCtrlMs = 250 };
    enum { kRetryMinMs = 100, kRetryMaxMs = 8000, kRetryStopMaxMs = 1000 };
    enum { kIdleTries = 6 }; // parada que nadie necesita: se deja hasta que haya otra peticion
    enum Event { kNothing = 0, kDelivered, kFailed };

    RumblePlan plan;
    u8  phase;
    u8  step;
    u8  prevFailed;
    u8  cancelled;
    u8  want;     // hay algo pendiente de entregar
    u8  everSent;
    u8  maybeOn;  // se mando fuerza y aun no se entrego una parada
    u8  fails;
    u8  player;   // ultimo jugador entregado (0xFF = ninguno)
    u8  planPlayer;
    u16 left, right;         // ultimos valores entregados
    u16 planLeft, planRight;
    u32 stepMs, sentMs, failMs;

    void Reset() {
        memset(this, 0, sizeof(*this));
        player = 0xFFu;
    }

    bool Busy() const { return phase != kIdle; }
    bool OwesStop() const { return maybeOn != 0u; }

    u32 RetryDelay(bool stop) const {
        if (fails == 0u) return 0u;
        u32 d = kRetryMinMs;
        for (u8 i = 1u; i < fails && d < static_cast<u32>(kRetryMaxMs); ++i) d *= 2u;
        const u32 cap = stop ? static_cast<u32>(kRetryStopMaxMs) : static_cast<u32>(kRetryMaxMs);
        return d < cap ? d : cap;
    }

    // Decide si toca enviar (l, r) al jugador pl. Si devuelve true, el llamador
    // rellena plan y llama a Start.
    bool Due(u32 now, u16 l, u16 r, u8 pl, const RumbleTiming& t) {
        if (phase != kIdle) return false;
        const bool stop = (l == 0u && r == 0u);
        const bool keep = maybeOn != 0u && everSent != 0u && (now - sentMs) >= t.refreshMs;
        if (want == 0u && !keep) return false;
        if (stop && maybeOn == 0u && (t.onlyIfAsked != 0u || fails >= kIdleTries)) {
            want = 0u;
            return false;
        }
        if (fails != 0u && (now - failMs) < RetryDelay(stop)) return false;
        const bool urgent = t.strictGap == 0u && (stop || pl != player || keep);
        if (everSent != 0u && !urgent && (now - sentMs) < t.gapMs) return false;
        return true;
    }

    void Start(u32 now, u16 l, u16 r, u8 pl) {
        planLeft = l;
        planRight = r;
        planPlayer = pl;
        want = 0u;
        step = 0u;
        prevFailed = 0u;
        cancelled = 0u;
        stepMs = now;
        phase = kSubmit;
    }

    Event Finish(u32 now, bool ok) {
        phase = kIdle;
        const bool on = planLeft != 0u || planRight != 0u;
        if (ok) {
            left = planLeft;
            right = planRight;
            player = planPlayer;
            sentMs = now;
            everSent = 1u;
            maybeOn = on ? 1u : 0u;
            fails = 0u;
            return kDelivered;
        }
        if (on) maybeOn = 1u; // pudo llegar aunque no conste
        want = 1u;
        failMs = now;
        if (fails < 200u) ++fails;
        return kFailed;
    }

    Event Pump(const RumbleIo& io, u32 now) {
        while (phase != kIdle) {
            if (step >= plan.count) return Finish(now, plan.count != 0u && prevFailed == 0u);
            const RumbleStep& st = plan.step[step];
            int res = 0;
            if (phase == kSubmit) {
                if ((st.flags & RUMBLE_FALLBACK) != 0u && prevFailed == 0u) {
                    ++step;
                    continue;
                }
                const int q = io.submit(io.ctx, st);
                if (q > 0) {
                    phase = kFlight;
                    cancelled = 0u;
                    stepMs = now;
                    return kNothing;
                }
                if (q == 0 && (now - stepMs) < static_cast<u32>(kStepCtrlMs)) return kNothing;
                res = -1;
            } else {
                res = io.poll(io.ctx, st.via);
                if (res == 0) {
                    const u32 limit = (st.via == RUMBLE_VIA_INT) ? static_cast<u32>(kStepIntMs)
                                                                 : static_cast<u32>(kStepCtrlMs);
                    if (cancelled == 0u && (now - stepMs) >= limit) {
                        cancelled = 1u;
                        io.cancel(io.ctx, st.via);
                    }
                    return kNothing; // el TRB no se reutiliza hasta que USBD lo devuelva
                }
                if (cancelled != 0u) res = -1;
            }
            const bool failed = res < 0;
            const bool nextIsFallback = (step + 1u) < plan.count &&
                                        (plan.step[step + 1u].flags & RUMBLE_FALLBACK) != 0u;
            prevFailed = (failed && (st.flags & RUMBLE_OPTIONAL) == 0u) ? 1u : 0u;
            if (prevFailed != 0u && !nextIsFallback) return Finish(now, false);
            ++step;
            stepMs = now;
            phase = kSubmit;
        }
        return kNothing;
    }
};

// Un mando Bluetooth o BLE: reenvio antes de que caduque la orden y parada
// garantizada. Lo usa un solo hilo (el del Bluetooth).
struct RadioRumble {
    // El reenvio dura como mucho esto desde la ultima llamada del juego. Es mas
    // que lo que ningun mando aguantaba sin reenvio (DualShock 3, unos 5 s).
    enum { kHoldMaxMs = 10000 };
    // Pasado este retraso el reenvio deja de ceder su turno al audio.
    enum { kYieldMs = 400 };
    enum { kRetryMs = 20 };
    enum What { kNone = 0, kNew, kKeep };

    u8  pending;
    u8  everSent;
    u8  maybeOn;
    u8  failed;
    u8  player;
    u8  stopAfter; // pulso sin enviar y el juego ya pidio parar: va el pulso y luego la parada
    u8  pulse;     // pulso enviado: su parada espera gapMs para que se note
    u16 left, right; // lo que se quiere ahora
    u16 askLeft, askRight; // lo ultimo que pidio el juego
    u32 askMs, sentMs, failMs;

    void Reset() {
        memset(this, 0, sizeof(*this));
        player = 0xFFu;
    }

    // Cada peticion del juego, aunque repita valores.
    void Ask(u32 now, u16 l, u16 r) {
        // Con el motor parado, un pulso mas corto que gapMs se perdia entero.
        if (l == 0u && r == 0u && pending != 0u && failed == 0u && maybeOn == 0u &&
            (left != 0u || right != 0u)) {
            stopAfter = 1u;
            askMs = now;
            return;
        }
        stopAfter = 0u;
        left = l;
        right = r;
        askMs = now;
        pending = 1u;
    }

    // Lo que el juego dejo en las variables compartidas. Un cambio se ve aunque la
    // marca (asked) llegue antes que los valores. resend: repetir valores se envia.
    void Poll(u32 now, u16 l, u16 r, bool asked, bool resend) {
        if (!asked && l == askLeft && r == askRight) return;
        askLeft = l;
        askRight = r;
        if (!resend && everSent != 0u && stopAfter == 0u && l == left && r == right) {
            askMs = now;
            return;
        }
        Ask(now, l, r);
    }

    What Due(u32 now, u8 pl, const RumbleTiming& t) {
        // refreshMs 0: la orden no caduca, no se reenvia ni se corta.
        const bool on = left != 0u || right != 0u;
        if (t.refreshMs != 0u && on && (now - askMs) >= static_cast<u32>(kHoldMaxMs)) {
            left = right = 0u;
            pending = 1u;
        }
        if (failed != 0u && (now - failMs) < static_cast<u32>(kRetryMs)) return kNone;
        if (pending != 0u) {
            const bool urgent = t.strictGap == 0u && pulse == 0u && ((left == 0u && right == 0u) || pl != player);
            if (everSent != 0u && !urgent && (now - sentMs) < t.gapMs) return kNone;
            return kNew;
        }
        if (t.refreshMs != 0u && maybeOn != 0u && (now - sentMs) >= t.refreshMs) return kKeep;
        return kNone;
    }

    bool MustNotYield(u32 now, const RumbleTiming& t) const {
        return (now - sentMs) >= static_cast<u32>(t.refreshMs) + static_cast<u32>(kYieldMs);
    }

    void Sent(u32 now, u8 pl, bool ok) {
        if (!ok) {
            failed = 1u;
            failMs = now;
            if (stopAfter != 0u) { // un pulso atrasado no vale: queda la parada
                stopAfter = 0u;
                left = right = 0u;
            }
            return; // pending sigue puesto: la parada no se pierde
        }
        failed = 0u;
        pending = 0u;
        everSent = 1u;
        player = pl;
        sentMs = now;
        maybeOn = (left != 0u || right != 0u) ? 1u : 0u;
        pulse = stopAfter;
        if (stopAfter != 0u) {
            stopAfter = 0u;
            left = right = 0u;
            pending = 1u;
        }
    }
};
