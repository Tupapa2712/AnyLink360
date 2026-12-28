// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// Estado del Wi-Fi que comparten los transportes, el enlace y el Manager (W8), y
// unico dueno de wifi.ini: solo lo lee y lo escribe TickPassive, en el bucle
// principal. Los demas trabajan con la copia en memoria, bajo un cerrojo que
// nunca se tiene durante una operacion de disco.
//
// La clave de una red entra por WifiStore_Do y no sale por ningun sitio: ni en
// las listas ni en el log.

#include "wifi_link.h"
#include "wifi_selector.h"
#include "../anylink_ipc.h"

void WifiStore_Init();                          // antes que nada; una vez
void WifiStore_SetAppsDir(const char* dir);
void WifiStore_SetEnabled(bool on);             // wifi= de config.ini, tambien en marcha
void WifiStore_TickPassive(u32 nowMs);

// --- Hilo del Wi-Fi ----------------------------------------------------------
// Rellena load, command y event; ctx no se usa.
void WifiStore_FillLinkHost(WifiLinkHost* host, void (*log)(void* ctx, bool error, const char* line));
void WifiStore_SetRate(u32 mbps);               // 0: el driver no lo sabe

// --- Hilo de servicio de un transporte ---------------------------------------
// fixed: driver obligado (adaptador con su propio transporte); si no, el de la tabla.
void WifiStore_Attach(u16 vid, u16 pid, u8 fixed);
void WifiStore_Detach();
u8   WifiStore_NextDriver();                    // WIFI_DRV_NONE: no queda ninguno
void WifiStore_DriverStarted();                 // el chip arranco
// El actual no arranco. false: ya habia funcionado en este arranque, asi que se
// puede recuperar; true: descartado hasta reiniciar.
bool WifiStore_DriverFailed();
// El enlace no ve redes o no conecta y queda otro driver, o se eligio otro en el
// Manager. TakeSwitch lo recoge; despues, NextDriver.
bool WifiStore_SwitchPending();
void WifiStore_TakeSwitch();

// --- IPC (hilo del titulo). Valores en anylink_ipc.h -------------------------
bool WifiStore_Info(AnyLinkWifiInfo* out);      // menos enabled, ui y country, que pone main
u32  WifiStore_List(u32 kind, u32 index, AnyLinkWifiNet* out);     // cuantas hay
u32  WifiStore_Do(u32 op, u32 value, const AnyLinkWifiRequest* req);
