// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// La reserva de memoria del sistema, de mentira: cuenta, falla cuando se le pide y deja sin
// acceso lo devuelto, para que usarlo despues salte.
#include <map>
#include "xtl.h"

static std::map<void*, SIZE_T> g_blocks;
static int g_allocs = 0, g_failAt = -1, g_failLeft = 0;     // falla desde la reserva N, tantas veces
static size_t g_liveBytes = 0;
extern "C" PVOID __stdcall ExAllocatePoolTypeWithTag(ULONG bytes, ULONG, ULONG type) {
    CHECK(type == 2u);
    const int n = g_allocs++;
    if (g_failAt >= 0 && n >= g_failAt && g_failLeft > 0) { --g_failLeft; return NULL; }
    void* const p = VirtualAlloc(NULL, bytes, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
    memset(p, 0xCD, bytes);     // la reserva real no viene a cero
    g_blocks[p] = bytes;
    g_liveBytes += bytes;
    return p;
}
extern "C" VOID __stdcall ExFreePool(PVOID p) {
    CHECK(g_blocks.count(p) == 1u);
    g_liveBytes -= g_blocks[p];
    g_blocks.erase(p);
    VirtualFree(p, 0, MEM_DECOMMIT);    // la direccion no se reutiliza: leerla da excepcion
}

