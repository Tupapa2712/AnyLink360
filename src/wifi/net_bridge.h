// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// El Wi-Fi como tarjeta de red de la consola (kernel 17559). Diseno en
// docs/wifi/NET_BRIDGE.md.
//
// Todo se llama desde el hilo del Wi-Fi, en PASSIVE_LEVEL, salvo NetBridge_Wake,
// que vale desde cualquier contexto (tambien un callback USB en DISPATCH).

#include "net_prefer.h"

bool NetBridge_Open(NetPreference prefer);  // false: no disponible en este arranque
void NetBridge_Close();                     // suelta clientes y devuelve la red

void NetBridge_SetAdapter(const u8* mac);   // MAC en el aire; NULL: ya no hay adaptador
bool NetBridge_AdapterLink();
void NetBridge_SetLink(bool up);            // asociado y con claves, o no
void NetBridge_Service(u32 nowMs);          // cada vuelta del hilo

bool NetBridge_Receive(const u8* eth, u32 len);     // trama del aire hacia la consola
u32  NetBridge_PopTx(u8* out, u32 cap);             // trama de la consola; 0: no hay
void NetBridge_Wait(u32 ms);                // duerme hasta que haya trabajo o pase ese tiempo
void NetBridge_Wake();
