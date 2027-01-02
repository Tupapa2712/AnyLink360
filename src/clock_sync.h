// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// Sincronizacion automatica de fecha/hora en consola cuando el reloj vuelve a
// 2005-11-22 tras desconectar la Xbox 360 de la corriente (evita TLS error 54).
void ClockSync_LogBootClock();
void ClockSync_NotifyLinkUp(const char* sourceTag);
void ClockSync_Shutdown();
