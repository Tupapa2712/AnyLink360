// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// Reparto del ancho de banda USB entre HID, Bluetooth (HCI) y Wi-Fi (W1).
// Cabecera pura. Cada driver Wi-Fi pide permiso aqui antes de encolar una
// transferencia bulk; HID y HCI no preguntan nunca y no cambian.
//
// USBD ya reserva las interrupciones y el isocrono. El riesgo son los bulk: el
// Wi-Fi puede llenar la cola del controlador y retrasar los ACL de los mandos
// Bluetooth, que tambien van por bulk.

#include "../bt_chipset_db.h"

struct UsbBwLoad {
    bool highSpeed;         // el adaptador Wi-Fi esta a 480 Mbit/s
    bool hidTxPending;      // informes HID (USB o ACL) esperando salir
    bool hciTxPending;      // comandos o ACL esperando salir
    bool btAudioActive;     // A2DP o HFP en marcha
    u8   inputDevices;      // mandos y perifericos activos
};

struct UsbBwState {
    u32  windowStartMs;
    u32  usedBytes;
    u32  blockedSinceMs;
    bool blocked;
};

static const u32 USB_BW_WINDOW_MS = 4u;
static const u32 USB_BW_STARVE_MS = 20u;            // el Wi-Fi no se para mas que esto
static const u32 USB_BW_MIN_GRANT = 1600u;          // una trama 802.11 con cabeceras
static const u32 USB_BW_FULL_BYTES_PER_MS = 1000u;  // bulk util a 12 Mbit/s
static const u32 USB_BW_HIGH_BYTES_PER_MS = 30000u; // margen conservador a 480 Mbit/s

inline void UsbBw_Init(UsbBwState* s, u32 nowMs) {
    s->windowStartMs = nowMs;
    s->usedBytes = 0u;
    s->blockedSinceMs = nowMs;
    s->blocked = false;
}

// Bytes de Wi-Fi por ventana: 70 %, o 40 % con audio Bluetooth, menos 64 bytes
// por ms y mando. Nunca menos de una trama.
inline u32 UsbBw_WindowBudget(const UsbBwLoad& l) {
    const u32 perMs = l.highSpeed ? USB_BW_HIGH_BYTES_PER_MS : USB_BW_FULL_BYTES_PER_MS;
    const u32 share = perMs * (l.btAudioActive ? 40u : 70u) / 100u;
    const u32 input = 64u * l.inputDevices;
    const u32 budget = share > input ? (share - input) * USB_BW_WINDOW_MS : 0u;
    return budget > USB_BW_MIN_GRANT ? budget : USB_BW_MIN_GRANT;
}

inline u8 UsbBw_MaxWifiInFlight(const UsbBwLoad& l) {
    if (l.hidTxPending || l.hciTxPending) return 1u;
    return (l.btAudioActive || !l.highSpeed) ? 2u : 4u;
}

// Bytes que el Wi-Fi puede encolar ahora (0: esperar a la vuelta siguiente).
// Puede ser menos de lo pedido: el driver agrupa entonces menos tramas.
inline u32 UsbBw_Request(UsbBwState* s, const UsbBwLoad& l, u32 nowMs, u32 wanted, u8 inFlight) {
    if (wanted == 0u) return 0u;
    if (nowMs - s->windowStartMs >= USB_BW_WINDOW_MS) {
        s->windowStartMs = nowMs;
        s->usedBytes = 0u;
    }
    if (inFlight >= UsbBw_MaxWifiInFlight(l)) return 0u;
    if (l.hidTxPending || l.hciTxPending) {
        if (!s->blocked) {
            s->blocked = true;
            s->blockedSinceMs = nowMs;
        }
        if (nowMs - s->blockedSinceMs < USB_BW_STARVE_MS) return 0u;
        s->blockedSinceMs = nowMs; // una trama y vuelta a esperar
        const u32 one = wanted < USB_BW_MIN_GRANT ? wanted : USB_BW_MIN_GRANT;
        s->usedBytes += one;
        return one;
    }
    s->blocked = false;
    const u32 budget = UsbBw_WindowBudget(l);
    if (s->usedBytes >= budget) return 0u;
    const u32 room = budget - s->usedBytes;
    if (room < wanted && room < USB_BW_MIN_GRANT) return 0u; // no cabe ni una trama
    const u32 grant = wanted < room ? wanted : room;
    s->usedBytes += grant;
    return grant;
}
