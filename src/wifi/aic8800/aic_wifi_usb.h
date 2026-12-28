// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// Interfaz Wi-Fi del AIC8800D80 ya en marcha (A69C:8D81, A69C:8D83, 368B:8D81)
// en USBD. Es otro nodo del mismo adaptador que el Bluetooth: no toca nada de
// el. Solo se reclama con wifi=1; si no, el acople es el de siempre.
//
// Procedencia: codigo propio; ver aic_wifi.h. Licencia sin aclarar, ver
// docs/LICENCIAS_v6.md. Solo con ANYLINK_WIFI_AIC=1.
#if ANYLINK_WIFI_AIC

#include "aic_wifi.h"

bool AicWifiUsb_Initialize();
void AicWifiUsb_Shutdown();                 // despues de WifiThread_Shutdown
void AicWifiUsb_SetAppsDir(const char* dir);
void AicWifiUsb_SetCountry(const char* configured, u32 consoleCountry);

// USBD, en DISPATCH_LEVEL. TryAddDevice debe ver todos los AddDevice.
bool AicWifiUsb_MatchInterface(const u8* ifDesc, u16 vid, u16 pid);
bool AicWifiUsb_TryAddDevice(void* device, u16 vid, u16 pid);
bool AicWifiUsb_IsDevice(void* device);
void AicWifiUsb_RemoveDevice(void* device);

void AicWifiUsb_TickPassive();              // bucle principal
u8   AicWifiUsb_UiState();                  // WifiUiState, contando el firmware que falta

#endif // ANYLINK_WIFI_AIC
