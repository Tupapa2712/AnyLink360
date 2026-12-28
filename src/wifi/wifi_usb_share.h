// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// Partes puras que comparten los transportes USB de los drivers Wi-Fi (W6).

#include "usb_bandwidth_policy.h"

// El Bluetooth y el Wi-Fi comparten VID:PID: a quien pertenece el nodo que
// entrega AddDevice. Se mira primero su endpoint bulk de entrada; el orden de
// las llamadas solo decide si ese dato no distingue las interfaces.
struct WifiUsbMatchState {
    bool pending;           // interfaz Wi-Fi aceptada, sin su AddDevice
    bool lastWasOurs;       // la ultima oferta de este dispositivo fue la nuestra
    bool otherMatch;        // antes se ofrecio la interfaz Bluetooth
    bool otherAdd;          // ya llego el AddDevice de otra interfaz
};

inline bool WifiUsb_IsOurNode(const WifiUsbMatchState* m, u8 nodeBulkIn, u8 ourBulkIn) {
    if (!m->pending) return false;
    if (nodeBulkIn == ourBulkIn && nodeBulkIn != 0u) return true;
    return m->lastWasOurs && (!m->otherMatch || m->otherAdd);
}

// Reparto de recepcion: lo recibido se paga con el permiso de la politica antes
// de volver a pedir datos.
struct WifiUsbRxShare { u32 debt; };

// Bytes validos de una recepcion terminada. Detras quedan restos de tramas
// anteriores: leer lo pedido en vez de lo recibido las procesaba otra vez.
inline u32 WifiUsb_RxBytes(u32 received, u32 requested) { return received < requested ? received : requested; }

inline bool WifiUsb_MayArmRx(WifiUsbRxShare* r, UsbBwState* s, const UsbBwLoad& l, u32 nowMs, u8 inFlight) {
    if (inFlight >= UsbBw_MaxWifiInFlight(l) && inFlight != 0u) return false;
    if (r->debt != 0u) r->debt -= UsbBw_Request(s, l, nowMs, r->debt, 0u);
    return r->debt == 0u;
}

// Endpoints bulk de una interfaz, en el orden del descriptor.
struct WifiUsbEndpoints {
    u8  ifNum;
    u8  inCount, outCount;
    u8  in[2];
    u8  out[8];
    u16 maxPkt;
};

// Descriptor de la interfaz seguido de sus endpoints, hasta len bytes. Exige
// clase FF, alternativa 0, el mismo tamano en todos y al menos uno de cada.
inline bool WifiUsb_ParseInterface(const u8* d, u32 len, WifiUsbEndpoints* out) {
    static const WifiUsbEndpoints none = { 0, 0, 0, { 0 }, { 0 }, 0 };
    *out = none;
    if (len < 9u || d[0] < 9u || d[1] != 4u || d[3] != 0u || d[5] != 0xFFu) return false;
    out->ifNum = d[2];
    u32 off = d[0];
    while (off + 2u <= len) {
        const u8* e = d + off;
        if (e[0] < 2u || off + e[0] > len || e[1] == 0x04u || e[1] == 0x0Bu || e[1] == 0x02u) break;
        if (e[1] == 0x05u && e[0] >= 7u && (e[3] & 3u) == 2u) {
            const u16 mps = static_cast<u16>((e[4] | (e[5] << 8)) & 0x07FFu);
            if (out->maxPkt == 0u) out->maxPkt = mps;
            if (mps != out->maxPkt) return false;
            if ((e[2] & 0x80u) != 0u) {
                if (out->inCount < 2u) out->in[out->inCount++] = e[2];
            } else if (out->outCount < 8u) {
                out->out[out->outCount++] = e[2];
            }
        }
        off += e[0];
    }
    return out->inCount != 0u && out->outCount != 0u;
}
