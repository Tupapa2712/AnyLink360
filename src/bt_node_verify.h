// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// Verificacion pura de nodos USB Bluetooth (compartida con tests host).
// Reglas universales para cualquier dongle BT/allowlist:
//  - Nunca Microsoft 0x045E, Mass Storage 0x08 ni hubs 0x09.
//  - Acepta clase HCI estandar 0xE0/0x01/0x01.
//  - Acepta VID/PID en allowlist BT o que coincidan con el adaptador acoplado.
//  - Nunca rechaza un nodo que llego por AddDevice directo (nodo actual) ni
//    un nodo de cold-probe ya validado, salvo las exclusiones anteriores.

#include <stdint.h>

struct BtNodeDescInfo {
    uint16_t vid;
    uint16_t pid;
    uint8_t  devClass;
    uint8_t  devSubClass;
    uint8_t  devProtocol;
};

static inline bool BtNodeVerify_IsExcluded(const BtNodeDescInfo& d) {
    if (d.vid == 0x045Eu) return true;
    if (d.devClass == 0x08u || d.devClass == 0x09u) return true;
    return false;
}

static inline bool BtNodeVerify_IsBtHciClass(const BtNodeDescInfo& d) {
    return d.devClass == 0xE0u && d.devSubClass == 0x01u && d.devProtocol == 0x01u;
}

static inline bool BtNodeVerify_IsValidResetTarget(const BtNodeDescInfo& d,
                                                   bool isAllowlisted,
                                                   bool matchesKnownAdapter,
                                                   bool isCurrentDevice,
                                                   bool directAddNode) {
    if (BtNodeVerify_IsExcluded(d)) return false;
    if (BtNodeVerify_IsBtHciClass(d)) return true;
    if (isAllowlisted) return true;
    if (matchesKnownAdapter) return true;
    // Nodo acoplado por AddDevice directo o cold-probe ya validado: nunca se
    // rechaza por clase (algunos clones enumeran como 0x00/0xFF o compuesto).
    if (isCurrentDevice || directAddNode) return true;
    return false;
}

// Aparcado, con el nodo en manos del driver generico de interfaces y sin ninguna interfaz
// creada: nadie lo reclamo, asi que ofrecerlo otra vez no quita nada a nadie.
static inline bool BtNodeVerify_IsParkedUnclaimed(bool parked, bool parentIsInterfaceLevelDriver, bool noChildren,
                                                  uint32_t claimedChildCount) {
    return parked && parentIsInterfaceLevelDriver && noChildren && claimedChildCount == 0u;
}

// Que hacer con un puerto ocupado al cargar el plugin. UnrecognizedPort conserva el bit
// aunque un driver haya reclamado despues el aparato: estar en la tabla no basta para
// volver a ofrecerlo. Hacerlo con uno en uso lo deja sordo (Ethernet y Bluetooth, 6.0).
enum BtColdPortAction { BT_COLD_PORT_SKIP = 0, BT_COLD_PORT_DESCEND, BT_COLD_PORT_REPORT, BT_COLD_PORT_RESET };
static inline BtColdPortAction BtNodeVerify_ColdPortAction(bool parked, bool isHub, bool nodeFree,
                                                           bool alreadyTried, bool wanted) {
    if (isHub) return BT_COLD_PORT_DESCEND;
    if (!nodeFree) return BT_COLD_PORT_SKIP;
    if (parked) return alreadyTried ? BT_COLD_PORT_SKIP : BT_COLD_PORT_REPORT;
    return wanted ? BT_COLD_PORT_RESET : BT_COLD_PORT_SKIP;
}

// Determina si es seguro abrir EP0 para leer descriptores HW en [BT-COLD].
// Solo se permite si el nodo NO tiene driver (NULL) o es un padre compuesto de
// USBD (UsbdInterfaceLevelDriverObject) con >= 1 hijo valido y 0 reclamados.
// Jamas abre EP0 sobre nodos con driver ajeno ni ya gestionados por AnyLink.
static inline bool BtNodeVerify_CanProbeColdEp0(bool parentDriverNull,
                                                bool parentIsInterfaceLevelDriver,
                                                uint32_t validChildCount,
                                                uint32_t claimedChildCount,
                                                bool alreadyManagedByAnyLink) {
    if (alreadyManagedByAnyLink) return false;
    if (parentDriverNull) return true;
    if (parentIsInterfaceLevelDriver && validChildCount > 0u && claimedChildCount == 0u) {
        return true;
    }
    return false;
}
