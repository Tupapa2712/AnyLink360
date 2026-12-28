// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <xtl.h>

// Hilo de sistema en la CPU 3, que no muere al cambiar de juego. Arranca ya. En
// *status (puede ser NULL) queda el codigo del kernel. NULL si no se pudo.
HANDLE WifiSys_StartThread(LPTHREAD_START_ROUTINE proc, DWORD stackBytes, DWORD* status);
