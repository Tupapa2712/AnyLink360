// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// Bloque grande que solo existe si hace falta. Se pide una vez, a cero, desde un hilo a
// IRQL 0, y no se suelta al desconectar: asi un callback que llega tarde nunca toca
// memoria devuelta. Quien lo usa lee el puntero una sola vez con OnceBuffer_Get y
// trabaja con esa copia; NULL = sin memoria o sin pedir todavia.

#include <string.h>
#include "sys_mem.h"

#ifdef _XBOX
#define ONCE_BUFFER_SYNC() __lwsync()
#else
#include <windows.h>
#define ONCE_BUFFER_SYNC() MemoryBarrier()
#endif

typedef void* volatile OnceBuffer;

// Vale en cualquier IRQL.
static __inline void* OnceBuffer_Get(OnceBuffer& slot) {
    void* const p = slot;
    ONCE_BUFFER_SYNC();     // lo que hay dentro, despues del puntero
    return p;
}

// Solo a IRQL 0. Repetir es gratis; si dos hilos llegan a la vez queda un bloque.
static __inline void* OnceBuffer_Ensure(OnceBuffer& slot, unsigned bytes) {
    void* p = OnceBuffer_Get(slot);
    if (p) return p;
    p = SysMem_Alloc(bytes);
    if (!p) return NULL;
    memset(p, 0, bytes);
    ONCE_BUFFER_SYNC();     // el contenido a cero, antes de que nadie vea el puntero
    void* const other = InterlockedCompareExchangePointer(const_cast<void**>(&slot), p, NULL);
    if (!other) return p;
    SysMem_Free(p);
    ONCE_BUFFER_SYNC();
    return other;
}

// Al descargar el plugin, en dos tiempos: primero se retira el puntero y se deja pasar un
// momento (un DPC que ya lo habia leido acaba en microsegundos); despues se devuelve con
// SysMem_Free.
static __inline void* OnceBuffer_Take(OnceBuffer& slot) {
    void* const p = slot;
    slot = NULL;
    ONCE_BUFFER_SYNC();
    return p;
}
