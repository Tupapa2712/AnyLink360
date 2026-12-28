// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// Politica pura para los puntos auditados de la capa NIC de #59.
struct EnetNicPolicy {
    // XNET_OPT_NODE_ID: la direccion Ethernet es de 6 bytes.
    static const unsigned int kNodeIdOption = 0x2F00u;
    static const unsigned int kNodeIdLength = 6u;

    static bool IsStandardRetailUser(bool validUser, bool standardFilter) {
        return validUser && standardFilter;
    }

    // Escanear g_NicEmac debe atender a TODOS los usuarios retail existentes,
    // no solo al primero; si no, el segundo CNicUser (netiso/WebRTC) queda sin
    // adjuntar y las operaciones de red posteriores pueden caer en el driver
    // nativo o en una ruta no inicializada.
    static bool ShouldContinueExistingUserScan(unsigned int visited, unsigned int limit) {
        return visited < limit;
    }
};

// #59: entre nuestro desacople y el NicDetach original, el CNicUser sigue en la
// lista del kernel y el escaneo del worker podia volver a adjuntarlo justo antes
// de que se liberase. El escaneo toma la generacion antes de leer la lista y solo
// adjunta si desde entonces no ha empezado ningun NicDetach.
struct EnetDetachGate {
    unsigned int generation;
    unsigned int active;

    void Begin() { ++generation; ++active; }
    void End() { if (active != 0u) --active; }
    bool AllowsScanAttach(unsigned int scanGeneration) const {
        return active == 0u && generation == scanGeneration;
    }
};
