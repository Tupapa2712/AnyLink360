// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// Atomicos y barrera comunes a la consola y a las pruebas en PC, para que las
// colas entre DPC e hilos se prueben con el mismo codigo que se publica.

#ifdef _XBOX
#include <xtl.h>
#define LF_BARRIER() __lwsync()
#else
#include <windows.h>
#define LF_BARRIER() MemoryBarrier()
#endif

static __forceinline LONG LfLoad(volatile LONG* p) {
    return InterlockedCompareExchange(p, 0, 0);
}

#ifdef _XBOX
// 0 = hilo, 1 = APC, 2 o mas = DPC/interrupcion (campo del PCR del kernel).
static __forceinline unsigned int KeGetCurrentIrql360() {
    unsigned char irql;
    __asm { lbz irql, 0x18(r13) }
    return irql;
}
#endif
