// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// Turno de la interfaz 0x08 de la consola entre USB Ethernet y Wi-Fi. Logica
// pura (solo Interlocked*, que da windows.h o xtl.h). Lo usa nic_arbiter.
//
// Quien quiere la interfaz necesita dos cosas: que sea el deseado y que nadie la
// tenga. El que la tiene la devuelve cuando deja de ser el deseado y ha soltado
// a sus clientes, asi que nunca la tienen los dos.

enum NicOwner {
    NIC_OWNER_NONE = 0,
    NIC_OWNER_ENET = 1,
    NIC_OWNER_WIFI = 2
};

struct NicTurn {
    bool shared;            // false: solo existe USB Ethernet, siempre con turno
    volatile LONG wanted;   // NicOwner
    volatile LONG holder;   // NicOwner
};

inline void NicTurn_Init(NicTurn* t, bool shared) {
    t->shared = shared;
    t->wanted = NIC_OWNER_ENET;
    t->holder = NIC_OWNER_NONE;
}

inline NicOwner NicTurn_Holder(NicTurn* t) {
    return static_cast<NicOwner>(InterlockedCompareExchange(&t->holder, 0, 0));
}

inline bool NicTurn_MayRun(NicTurn* t, NicOwner who) {
    if (!t->shared) return who == NIC_OWNER_ENET;
    return InterlockedCompareExchange(&t->wanted, 0, 0) == who;
}

inline bool NicTurn_Acquire(NicTurn* t, NicOwner who) {
    if (!t->shared) return who == NIC_OWNER_ENET;
    if (!NicTurn_MayRun(t, who)) return false;
    const LONG before = InterlockedCompareExchange(&t->holder, who, NIC_OWNER_NONE);
    return before == NIC_OWNER_NONE || before == who;
}

inline void NicTurn_Release(NicTurn* t, NicOwner who) {
    if (t->shared) InterlockedCompareExchange(&t->holder, NIC_OWNER_NONE, who);
}

inline void NicTurn_SetWanted(NicTurn* t, NicOwner who) {
    if (t->shared) InterlockedExchange(&t->wanted, who);
}
