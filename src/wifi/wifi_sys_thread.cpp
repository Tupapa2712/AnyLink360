// SPDX-License-Identifier: GPL-3.0-or-later
#include "wifi_sys_thread.h"

extern "C" {
    VOID __cdecl XapiThreadStartup(VOID (__cdecl *StartRoutine)(VOID*), VOID* StartContext);
    DWORD __stdcall ExCreateThread(PHANDLE pHandle, DWORD dwStackSize, LPDWORD lpThreadId,
                                   PVOID apiThreadStartup, LPTHREAD_START_ROUTINE lpStartAddress,
                                   LPVOID lpParameter, DWORD dwCreationFlagsMod);
}

// Hilo de sistema (0x2) fijado a la CPU 3: la mascara de CPU va en el byte alto.
static const DWORD kThreadFlags = 0x2u | ((1u << 3) << 24);

HANDLE WifiSys_StartThread(LPTHREAD_START_ROUTINE proc, DWORD stackBytes, DWORD* status) {
    HANDLE worker = NULL;
    DWORD id = 0u;
    const DWORD st = ExCreateThread(&worker, stackBytes, &id, reinterpret_cast<PVOID>(XapiThreadStartup),
                                    proc, NULL, kThreadFlags);
    if (status) *status = st;
    return worker;
}
