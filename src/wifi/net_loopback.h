// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// Red simulada para probar net_bridge en la consola sin adaptador Wi-Fi
// (diag_net_loopback=1). Contesta como un router: DHCP, ARP y ping a la puerta de
// enlace. No hay nada mas detras: ni DNS ni Internet. Logica pura.

#include "wifi_bytes.h"

struct NetLoopback {
    u32 discovers, offers, requests, acks, naks, informs, arps, pings, others;
    u8  lastDhcp;                   // ultimo tipo de mensaje DHCP recibido
};

// MAC que hace de adaptador y MAC del router simulado (administradas localmente).
extern const u8 kLoopStationMac[6];
extern const u8 kLoopRouterMac[6];
extern const u8 kLoopRouterIp[4];   // 10.77.0.1/24
extern const u8 kLoopClientIp[4];   // 10.77.0.100

void NetLoopback_Init(NetLoopback* n);
// Trama que envia la consola. Devuelve la longitud de la respuesta en out, o 0.
u32 NetLoopback_Handle(NetLoopback* n, const u8* eth, u32 len, u8* out, u32 cap);
