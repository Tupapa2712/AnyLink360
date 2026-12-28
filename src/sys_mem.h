// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// Memoria del plugin. En la consola sale siempre de la reserva del sistema: la del
// titulo desaparece al cambiar de juego, y un puntero que siga en uso colgaria la
// consola. Se pide el tipo de forma explicita para no depender del hilo que llame.

#ifdef _XBOX
#include <xtl.h>
extern "C" {
    PVOID __stdcall ExAllocatePoolTypeWithTag(ULONG bytes, ULONG tag, ULONG poolType);
    VOID  __stdcall ExFreePool(PVOID p);
}

static __inline void* SysMem_Alloc(unsigned bytes) {
    const ULONG kPoolSystem = 2u;
    return ExAllocatePoolTypeWithTag(bytes ? bytes : 1u, 0x416E794Cu, kPoolSystem); // "AnyL"
}

static __inline void SysMem_Free(void* p) {
    if (p) ExFreePool(p);
}
#else
#include <stdlib.h>
static __inline void* SysMem_Alloc(unsigned bytes) { return malloc(bytes ? bytes : 1u); }
static __inline void SysMem_Free(void* p) { free(p); }
#endif
