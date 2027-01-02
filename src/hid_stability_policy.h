// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// Politicas puras de estabilidad HID USB, handshake Switch Pro (#55) y
// reutilizacion segura de slots virtuales XInput (sin dependencias de XDK).
// Compartidas entre el plugin (MSVC PPC) y las pruebas host.

#include <stdint.h>

enum HidCloseAction {
    HID_CLOSE_WAIT       = 0,
    HID_CLOSE_PROCEED    = 1,
    HID_CLOSE_QUARANTINE = 2
};

struct HidClosePolicy {
    // Espera a que terminen todas las transferencias en vuelo (IN/OUT/CTRL/cbDepth)
    // antes de cerrar endpoints. Si excede el tiempo maximo, pasa a CUARENTENA
    // (fail-closed): NUNCA continua hacia RemoveDeviceComplete con TRBs vivos.
    static int EvaluateTransferWait(bool anyTransferBusy,
                                    uint32_t elapsedMs,
                                    uint32_t timeoutMs) {
        if (!anyTransferBusy) return HID_CLOSE_PROCEED;
        if (elapsedMs >= timeoutMs) return HID_CLOSE_QUARANTINE;
        return HID_CLOSE_WAIT;
    }

    // Espera el acuse de cierre de cada endpoint (epIn / epOut / ep0).
    // Si un endpoint no completa su cierre a tiempo, pasa a CUARENTENA:
    // NUNCA salta el cierre ni llama a UsbdRemoveDeviceComplete con endpoints abiertos.
    static int EvaluateEndpointCloseWait(bool closeDone,
                                         uint32_t stepElapsedMs,
                                         uint32_t stepTimeoutMs) {
        if (closeDone) return HID_CLOSE_PROCEED;
        if (stepElapsedMs >= stepTimeoutMs) return HID_CLOSE_QUARANTINE;
        return HID_CLOSE_WAIT;
    }

    // Solo es seguro completar UsbdRemoveDeviceComplete cuando USBD solicito
    // la retirada, no queda ningun TRB activo y todos los endpoints cerraron.
    static bool CanCompleteUsbdRemove(bool allTransfersIdle,
                                      bool allEndpointsClosed,
                                      bool usbdRequestedRemove) {
        return allTransfersIdle && allEndpointsClosed && usbdRequestedRemove;
    }
};

// Enfriamiento tras desvincular un slot virtual XInput antes de reutilizar
// el mismo (uid, ctx) para otro mando (ej. desconectar PS5 + conectar Series S
// con 3 mandos 360 originales activos). Da tiempo a XAM a terminar el unbind.
struct XvSlotRebindPolicy {
    static const uint32_t kDefaultCooldownMs = 200u;

    static bool CanReuseSlot(uint32_t unbindAtMs, uint32_t nowMs,
                             uint32_t cooldownMs = kDefaultCooldownMs) {
        if (unbindAtMs == 0u) return true;
        return static_cast<int32_t>(nowMs - unbindAtMs) >= static_cast<int32_t>(cooldownMs);
    }
};

// Maquina de estados no bloqueante para handshake USB de Nintendo Switch Pro
// y clones (NexiGo NS32, issue #55). Arma Interrupt IN ANTES de enviar 80 02
// y 80 04, evitando llenar el FIFO IN y provocar reinicios USB en bucle.
enum SwitchProHsState {
    SW_HS_IDLE      = 0,
    SW_HS_WAIT_INIT = 1,
    SW_HS_SENT_02   = 2,
    SW_HS_SENT_04   = 3,
    SW_HS_DONE      = 4
};

enum SwitchProHsAction {
    SW_HS_ACT_NONE           = 0,
    SW_HS_ACT_SEND_02        = 1,
    SW_HS_ACT_SEND_04        = 2,
    SW_HS_ACT_SEND_FULL_MODE = 3
};

struct SwitchProHandshakePolicy {
    static const uint32_t kWaitInitGraceMs  = 60u;
    static const uint32_t kWait02GraceMs    = 80u;
    static const uint32_t kFullModeDelayMs  = 800u;
    static const uint32_t kFullSeenDelayMs  = 100u;  // ya manda 0x30: no hay nada que esperar
    static const uint32_t kFullModeRetryMs  = 1200u;
    static const uint8_t  kMaxFullRetries   = 3u;

    // Steam Controller y Switch Pro no deben publicar pad.valid=1 hasta recibir
    // un reporte real decodificado (evita jugadores fantasma P2..P4 en reconexion).
    static bool ShouldStartPadValid(uint8_t hidFamily) {
        // HID_FAMILY_SWITCH_PRO = 3, HID_FAMILY_STEAM = 12
        return (hidFamily != 3u && hidFamily != 12u);
    }

    static int OnInputReport(uint8_t& state, uint8_t reportId, uint8_t subCode,
                             bool& fullReceived) {
        // Un 0x30 no acaba la secuencia: hay mandos (Flydigi Vader 4 Pro, #38) que lo mandan
        // desde el principio y se apagan si no reciben 80 04 y los subcomandos, como hacia la 4.1.
        if (reportId == 0x30u) fullReceived = true;
        if (state == SW_HS_WAIT_INIT) {
            if (reportId == 0x81u || reportId == 0x3Fu || reportId == 0x21u || reportId == 0x30u) {
                state = SW_HS_SENT_02;
                return SW_HS_ACT_SEND_02;
            }
        } else if (state == SW_HS_SENT_02) {
            if (reportId == 0x81u && (subCode == 0x02u || subCode == 0x01u || subCode == 0x03u)) {
                state = SW_HS_SENT_04;
                return SW_HS_ACT_SEND_04;
            }
        }
        return SW_HS_ACT_NONE;
    }

    static int OnTick(uint8_t& state, bool fullReceived,
                      uint32_t stateElapsedMs, uint8_t& fullRetries) {
        if (state == SW_HS_DONE || state == SW_HS_IDLE) {
            return SW_HS_ACT_NONE;
        }
        if (state == SW_HS_WAIT_INIT && stateElapsedMs >= kWaitInitGraceMs) {
            state = SW_HS_SENT_02;
            return SW_HS_ACT_SEND_02;
        }
        if (state == SW_HS_SENT_02 && stateElapsedMs >= kWait02GraceMs) {
            state = SW_HS_SENT_04;
            return SW_HS_ACT_SEND_04;
        }
        if (state == SW_HS_SENT_04) {
            if (fullReceived && fullRetries != 0u) {
                state = SW_HS_DONE;
                return SW_HS_ACT_NONE;
            }
            const uint32_t neededMs = (fullRetries != 0u) ? kFullModeRetryMs
                : (fullReceived ? kFullSeenDelayMs : kFullModeDelayMs);
            if (fullRetries < kMaxFullRetries && stateElapsedMs >= neededMs) {
                ++fullRetries;
                return SW_HS_ACT_SEND_FULL_MODE;
            }
        }
        return SW_HS_ACT_NONE;
    }

    static int OnTickAt(uint8_t& state, bool fullReceived,
                        uint32_t nowMs, uint32_t stateSinceMs, uint8_t& fullRetries) {
        const int32_t elapsed = static_cast<int32_t>(nowMs - stateSinceMs);
        return OnTick(state, fullReceived,
                      (stateSinceMs != 0u && elapsed > 0) ? static_cast<uint32_t>(elapsed) : 0u,
                      fullRetries);
    }
};

// Init USB minima para 057E:2009 (#55), con hid_switch_minimal_init=1 o
// tras dos conexiones seguidas sin un solo informe.
// Sin GET config, GET_CONFIGURATION ni SET_IDLE: el chip del NexiGo NS32
// parece abandonar si nadie sondea su Interrupt IN a tiempo (hipotesis).
enum SwitchProMinStep {
    SWMIN_OPEN_EP0 = 0,
    SWMIN_SET_CONFIG = 1,
    SWMIN_GET_REPORT_DESC = 2,
    SWMIN_OPEN_IN = 3,
    SWMIN_ARM_IN = 4,
    SWMIN_OPEN_OUT = 5,
    SWMIN_STEP_COUNT = 6
};

struct SwitchProMinimalInit {
    static const uint8_t  kEpIn = 0x81u;
    static const uint8_t  kEpOut = 0x01u;
    static const uint8_t  kMaxPacket = 64u;
    static const uint8_t  kInterval = 8u;
    // 0 = espera por evento (sin cuantizacion de ~15 ms de Sleep(1) en Xbox 360).
    static const uint32_t kPollStepMs = 0u;
    static const uint32_t kDescTimeoutMs = 100u;

    static bool IsTarget(uint16_t vid, uint16_t pid) {
        return vid == 0x057Eu && pid == 0x2009u;
    }

    static bool Applies(uint16_t vid, uint16_t pid, bool enabled) {
        return enabled && IsTarget(vid, pid);
    }

    // Cadencia de espera en la init normal: 057E:2009 usa evento (0 ms) para armar
    // Interrupt IN en pocos ms tambien con hid_switch_minimal_init=0 (#55).
    static uint32_t InitPollMs(uint16_t vid, uint16_t pid) {
        return IsTarget(vid, pid) ? kPollStepMs : 5u;
    }

    // Tres intentos (2 a 4 fallos) antes del freno de HidReconnectLoopPolicy; luego vuelve a la normal.
    static bool AutoAfter(uint32_t emptyDetaches) { return (emptyDetaches % 5u) >= 2u; }

    static int StepAt(int index) {
        static const uint8_t kOrder[SWMIN_STEP_COUNT] = {
            SWMIN_OPEN_EP0, SWMIN_SET_CONFIG, SWMIN_GET_REPORT_DESC,
            SWMIN_OPEN_IN, SWMIN_ARM_IN, SWMIN_OPEN_OUT
        };
        return (index >= 0 && index < SWMIN_STEP_COUNT)
            ? static_cast<int>(kOrder[index])
            : static_cast<int>(SWMIN_STEP_COUNT);
    }

    static const char* StepName(int step) {
        switch (step) {
            case SWMIN_OPEN_EP0:        return "EP0";
            case SWMIN_SET_CONFIG:      return "SET_CONFIGURATION";
            case SWMIN_GET_REPORT_DESC: return "GET_REPORT_DESC";
            case SWMIN_OPEN_IN:         return "abrir-IN";
            case SWMIN_ARM_IN:          return "armar-IN";
            case SWMIN_OPEN_OUT:        return "abrir-OUT";
            default:                    return "ninguno";
        }
    }
};

// Freno de bucle conectar/desconectar (#55). Tras kCycles desconexiones SIN un
// solo reporte en kWindowMs, el VID:PID:interfaz no se reclama en kBlockMs.
// El nodo USB separa puertos distintos: sus ciclos no se suman. MatchDevice no
// recibe el nodo, asi que el bloqueo vale para todo el VID:PID:interfaz.
// Sin memoria dinamica ni I/O: se usa solo desde los callbacks de USBD.
struct HidReconnectLoopPolicy {
    static const uint32_t kWindowMs = 10000u;
    static const uint32_t kBlockMs  = 30000u;
    static const int kCycles = 5;
    static const int kEntries = 8;

    struct Entry {
        uint16_t vid;
        uint16_t pid;
        uint8_t  ifNum;
        uint8_t  used;
        uint8_t  blocked;
        uint8_t  count;
        uint32_t node;
        uint32_t lastMs;
        uint32_t blockedAtMs;
        uint32_t times[kCycles];
    };
    struct Table { Entry e[kEntries]; };

    static void Expire(Entry& e, uint32_t nowMs) {
        if (e.used && e.blocked && (uint32_t)(nowMs - e.blockedAtMs) >= kBlockMs) {
            e.blocked = 0u;
            e.count = 0u;
        }
    }

    static Entry* Find(Table& t, uint16_t vid, uint16_t pid, uint8_t ifNum, uint32_t node) {
        for (int i = 0; i < kEntries; ++i) {
            Entry& e = t.e[i];
            if (e.used && e.vid == vid && e.pid == pid && e.ifNum == ifNum && e.node == node) return &e;
        }
        return 0;
    }

    static bool IsBlocked(Table& t, uint16_t vid, uint16_t pid, uint8_t ifNum, uint32_t nowMs) {
        for (int i = 0; i < kEntries; ++i) {
            Entry& e = t.e[i];
            Expire(e, nowMs);
            if (e.used && e.blocked && e.vid == vid && e.pid == pid && e.ifNum == ifNum) return true;
        }
        return false;
    }

    static bool IsBlockedVidPid(Table& t, uint16_t vid, uint16_t pid, uint32_t nowMs) {
        for (int i = 0; i < kEntries; ++i) {
            Entry& e = t.e[i];
            Expire(e, nowMs);
            if (e.used && e.blocked && e.vid == vid && e.pid == pid) return true;
        }
        return false;
    }

    // Registrar una desconexion. Devuelve true solo en la que activa el bloqueo.
    static bool OnDetach(Table& t, uint16_t vid, uint16_t pid, uint8_t ifNum, uint32_t node,
                         uint32_t reports, uint32_t nowMs) {
        Entry* e = Find(t, vid, pid, ifNum, node);
        if (reports != 0u) {
            if (e) { e->count = 0u; e->blocked = 0u; }
            return false;
        }
        if (!e) {
            // Hueco libre o, si no hay, el menos reciente.
            e = &t.e[0];
            for (int i = 0; i < kEntries; ++i) {
                if (!t.e[i].used) { e = &t.e[i]; break; }
                if ((uint32_t)(nowMs - t.e[i].lastMs) > (uint32_t)(nowMs - e->lastMs)) e = &t.e[i];
            }
            e->used = 1u;
            e->vid = vid;
            e->pid = pid;
            e->ifNum = ifNum;
            e->node = node;
            e->blocked = 0u;
            e->count = 0u;
        }
        Expire(*e, nowMs);
        e->lastMs = nowMs;
        if (e->blocked) return false;
        // times[0] es la desconexion mas antigua que aun cabe en la ventana.
        int keep = 0;
        for (int i = 0; i < e->count; ++i) {
            if ((uint32_t)(nowMs - e->times[i]) <= kWindowMs) e->times[keep++] = e->times[i];
        }
        if (keep >= kCycles) keep = kCycles - 1;
        e->times[keep++] = nowMs;
        e->count = static_cast<uint8_t>(keep);
        if (keep < kCycles) return false;
        e->blocked = 1u;
        e->blockedAtMs = nowMs;
        return true;
    }
};
