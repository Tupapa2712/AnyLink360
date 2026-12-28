// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// Politica pura del contador de ciclos de recuperacion BT (compartida con
// tests host). El contador es persistente entre re-enumeraciones, tiene un
// tope estricto de 3 ciclos totales y solo se reinicia tras completar la
// inicializacion HCI y permanecer estable al menos 30 s.
#include <stdint.h>

static const uint32_t BT_RECOVER_MAX_CYCLES = 3u;
static const uint32_t BT_RECOVER_STABLE_RESET_MS = 30000u;
static const uint32_t BT_RECOVER_REENUM_WAIT_MS = 3500u;
static const uint32_t BT_RECOVER_REENUM_POLL_MS = 100u;

struct BtRecoverCyclePolicy {
    static bool IsExhausted(uint32_t cycles) {
        return cycles >= BT_RECOVER_MAX_CYCLES;
    }

    // Intenta consumir un ciclo. Si ya se agotaron los 3, devuelve false y
    // NO modifica el contador (no hay bucle infinito 1/3).
    static bool TryBeginCycle(uint32_t& cycles, uint32_t& outCycleNumber) {
        if (cycles >= BT_RECOVER_MAX_CYCLES) {
            outCycleNumber = cycles;
            return false;
        }
        ++cycles;
        outCycleNumber = cycles;
        return true;
    }

    // Reset solo con inicializacion HCI completa y 30 s estables.
    static bool TryResetOnStable(uint32_t& cycles, bool hciInitComplete, uint32_t stableMs) {
        if (!hciInitComplete || stableMs < BT_RECOVER_STABLE_RESET_MS) return false;
        if (cycles == 0u) return false;
        cycles = 0u;
        return true;
    }
};

// Tras UsbdResetDevice se espera ~3500 ms sondeando si incremento attachGen.
// Si no se confirma la ejecucion del reset se usa una ventana corta para
// detectar re-enumeracion; sin ella se cierra el nodo obsoleto y se re-sondea
// el puerto verificado sin agotar mas ciclos que el tope estricto 3/3.
static const uint32_t BT_RECOVER_NO_RESET_RECHECK_MS = 1000u;

static inline bool BtRecover_ReenumDetected(uint32_t attachGenBefore, uint32_t attachGenAfter) {
    return attachGenAfter != attachGenBefore;
}

static inline bool BtRecover_KeepWaitingReenum(uint32_t attachGenBefore,
                                               uint32_t attachGenAfter,
                                               uint32_t elapsedMs) {
    if (BtRecover_ReenumDetected(attachGenBefore, attachGenAfter)) return false;
    return elapsedMs < BT_RECOVER_REENUM_WAIT_MS;
}

struct BtRecoverResetPolicy {
    // Ciclos 2/3 y 3/3 re-localizan el PortNode actual pasivamente
    // (RootHub -> PortNode) antes de resetear: nunca reutilizan a ciegas un
    // puntero que pudo quedar obsoleto tras el ciclo anterior.
    static bool ShouldRelocateBeforeReset(uint32_t cycleNumber) {
        return cycleNumber >= 2u;
    }

    static uint32_t ReenumWaitLimit(bool resetExecuted) {
        return resetExecuted ? BT_RECOVER_REENUM_WAIT_MS : BT_RECOVER_NO_RESET_RECHECK_MS;
    }

    static bool ShouldForceDetachAfterWait(bool reenumDetected, bool activeChanged,
                                           uint32_t waitedMs, bool resetExecuted) {
        if (reenumDetected || activeChanged) return false;
        return waitedMs >= ReenumWaitLimit(resetExecuted);
    }
};

static const uint32_t BT_RECOVER_BASE_SETTLE_MS = 800u;
static const uint32_t BT_RECOVER_LATE_CYCLE_SETTLE_MS = 1200u;

// En ciclos >= 2 (o tras warm reboot donde el MCU BT tarda mas en estabilizar
// EP0 tras UsbdResetDevice), ampliar el asentamiento previo al primer HCI_Reset.
static inline uint32_t BtRecover_PostAddExtraSettleMs(uint32_t recoverCycles) {
    return (recoverCycles >= 2u) ? BT_RECOVER_LATE_CYCLE_SETTLE_MS : BT_RECOVER_BASE_SETTLE_MS;
}

// En adaptadores Realtek tras un warm reboot (5V mantenidos, FW RAM previo con
// escaneo BLE activo), si SET_CONFIGURATION(0)->(1) ya se intento y HCI_Reset
// sigue atascado en EP0, intentar una sola vez LE_Set_Scan_Enable(0) + drop_fw
// (0xFC66) antes de consumir el siguiente ciclo UsbdResetDevice.
static inline bool BtRecover_ShouldTryRealtekDropFw(bool isRealtek,
                                                    bool kickRecoveryUsed,
                                                    bool dropFwUsed) {
    return isRealtek && kickRecoveryUsed && !dropFwUsed;
}

// Operacion permitida en arranque en frio BT sobre un nodo BT verificado sin
// reclamar (excluye siempre 0x045E, Mass Storage 0x08, hubs 0x09, audio 0x01,
// Ethernet allowlist y dispositivos con driver ajeno):
//  - Si el puerto esta en UnrecognizedPort (0x801A7FA0) y UsbdReportDeviceConnect
//    esta validado (kernel 17559) y aun no se probo para este puerto: reofertar
//    el puerto via UsbdReportDeviceConnect SIN reset de bus USB y SIN quemar
//    ningun ciclo de recuperacion (evita bloquear MCUs Realtek en warm reboot).
//  - En caso contrario (o si ReportDeviceConnect ya se probo sin AddDevice):
//    caer a UsbdResetDevice quirurgico si esta disponible.
enum BtColdReenumOp {
    BT_COLD_OP_NONE = 0,
    BT_COLD_OP_REPORT_CONNECT = 1,
    BT_COLD_OP_RESET_DEVICE = 2
};

struct BtColdReenumPolicy {
    static int ChooseColdReenumOp(bool inUnrecognizedTable,
                                  bool reportConnectAvailable,
                                  bool reportAlreadyTriedForPort,
                                  bool resetAvailable) {
        if (inUnrecognizedTable && reportConnectAvailable && !reportAlreadyTriedForPort) {
            return BT_COLD_OP_REPORT_CONNECT;
        }
        if (resetAvailable) {
            return BT_COLD_OP_RESET_DEVICE;
        }
        return BT_COLD_OP_NONE;
    }

    // Cuando un dongle BT estandar (0xE0/0x01/0x01) o allowlist esta en
    // UnrecognizedPort con descriptor cacheado valido y sin driver ajeno,
    // evitar sondeos EP0 redundantes sobre su EP0 cerrado antes de reofertarlo.
    static bool ShouldSkipEp0ProbeOnUnrecognized(bool inUnrecognizedTable,
                                                 bool cachedDescValid,
                                                 bool isDirectHciOrAllowlist) {
        return inUnrecognizedTable && cachedDescValid && isDirectHciOrAllowlist;
    }
};

// Puerto aparcado en UnrecognizedPort cuyo EP0 no contesta (#73): no se sabe que hay, porque la
// cache de USBD puede ser de otro dispositivo. Se reoferta una sola vez por puerto y arranque.
struct BtColdUnknownPorts {
    uint32_t tried[4];   // por controlador: bit = nivel * 8 + puerto

    static uint32_t Bit(int depth, uint32_t port) { return 1u << (static_cast<uint32_t>(depth) * 8u + port); }

    bool ShouldReoffer(uint32_t ctrl, int depth, uint32_t port, bool inUnrecognizedTable, bool ep0Ok) const {
        return inUnrecognizedTable && !ep0Ok && ctrl < 4u && depth >= 0 && depth < 4 && port < 8u &&
               (tried[ctrl] & Bit(depth, port)) == 0u;
    }
    void MarkTried(uint32_t ctrl, int depth, uint32_t port) { tried[ctrl] |= Bit(depth, port); }
};
