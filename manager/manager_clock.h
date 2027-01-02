// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <stddef.h>
#include "manager_https.h"

#define MANAGER_CLOCK_HTTP_HEAD_FMT "HEAD / HTTP/1.1\r\nHost: %s\r\nConnection: close\r\n\r\n"

enum ManagerClockSyncState {
    MCLK_IDLE = 0,
    MCLK_BUSY = 1,
    MCLK_OK   = 2,
    MCLK_FAIL = 3
};

void ManagerClock_Init();
void ManagerClock_Shutdown();
void ManagerClock_LogInitialState();

unsigned long long ManagerClock_GetSystemUnix();
bool ManagerClock_IsSystemClockValid();

// Devuelve true y rellena days/seconds para BearSSL solo cuando el reloj del
// sistema no es valido pero ya tenemos una hora UTC sincronizada en memoria.
bool ManagerClock_GetEffectiveBearSSLTime(unsigned int* outDays, unsigned int* outSeconds);

// Sincroniza de forma sincrona por SNTP (UDP 123) con respaldo HTTP Date: (TCP 80).
bool ManagerClock_SyncNow(bool force, char* sourceOut, size_t sourceCap,
                          AnyLinkHttpsCancelFn cancel, void* cancelUser);

// Sincronizacion asincrona para el boton manual de la pantalla Test de velocidad.
bool ManagerClock_StartAsyncSync();
bool ManagerClock_IsBusy();
ManagerClockSyncState ManagerClock_PollResult(char* formattedDateOut, size_t cap);
