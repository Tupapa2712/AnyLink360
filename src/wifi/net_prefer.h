// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// Quien debe tener la red de la consola: el cable o el Wi-Fi (net_prefer).
// Logica pura. "Cable" es USB Ethernet o la conexion propia de la consola.

#include "wifi_bytes.h"

enum NetPreference { NET_PREFER_ENET = 0, NET_PREFER_WIFI = 1 };

// Lo que tiene que durar un cambio para mover la red.
static const u32 NET_PREFER_HOLD_MS = 3000u;

struct NetPreferState {
    bool wifi;          // decision actual
    bool pending;       // hay un cambio esperando
    u32  sinceMs;
};

inline void NetPrefer_Init(NetPreferState* s) {
    s->wifi = false;
    s->pending = false;
    s->sinceMs = 0u;
}

// Devuelve true si la red debe ir por Wi-Fi. Si no hay ninguno, no cambia nada.
inline bool NetPrefer_Step(NetPreferState* s, NetPreference prefer, bool cableUp, bool wifiUp, u32 nowMs) {
    bool target = s->wifi;
    if (cableUp && wifiUp) target = prefer == NET_PREFER_WIFI;
    else if (cableUp) target = false;
    else if (wifiUp) target = true;
    if (target == s->wifi) {
        s->pending = false;
    } else if (!s->pending) {
        s->pending = true;
        s->sinceMs = nowMs;
    } else if (nowMs - s->sinceMs >= NET_PREFER_HOLD_MS) {
        s->wifi = target;
        s->pending = false;
    }
    return s->wifi;
}
