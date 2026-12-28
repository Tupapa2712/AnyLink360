// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "hid_parse.h"
#include "rumble_hd.h"
#include "rumble_policy.h"

// Vibracion por Bluetooth y BLE: plazos y bytes. Ver docs\VIBRACION.md.

// Plazos por Bluetooth. refreshMs 0: la orden no caduca en ese mando y el envio
// repetido no aporta nada (PS4: ademas cuelga a algunos clones).
static inline RumbleTiming Rumble_BtTiming(u8 family) {
    RumbleTiming t = { 50u, 0u, 0u, 0u };
    if (family == HID_FAMILY_SWITCH_PRO) {
        t.gapMs = 30u;
        t.refreshMs = 50u;
        t.strictGap = 1u;
    } else if (family == HID_FAMILY_XBOX_BT || family == HID_FAMILY_PS3) {
        t.refreshMs = 2000u;
    }
    return t;
}

// Informe 0x03 de Xbox por BLE, sin Report ID: motores activos, gatillos, izquierdo,
// derecho, duracion (2,55 s), espera y repeticiones.
static inline void Rumble_BuildXboxBle(u16 left, u16 right, u8 out[8]) {
    memset(out, 0, 8);
    out[0] = 0x03u;
    out[3] = static_cast<u8>((left >> 8) * 100u / 255u);
    out[4] = static_cast<u8>((right >> 8) * 100u / 255u);
    out[5] = 0xFFu;
}
