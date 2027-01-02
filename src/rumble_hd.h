// SPDX-License-Identifier: Zlib
// Copyright (C) 1997-2026 Sam Lantinga <slouken@libsdl.org>
//
// VERSION MODIFICADA: umbrales de amplitud de EncodeRumbleHighAmplitude y
// EncodeRumbleLowAmplitude de src/joystick/hidapi/SDL_hidapi_switch.c (SDL, commit
// 903bb11fb932a7808892210f9ad359d8561f8191). Los dos codigos de cada fila se calculan
// desde su posicion. No es el archivo original. Licencia: third_party/licenses/Zlib-SDL.txt
#pragma once

#include "bt_chipset_db.h"
#include <string.h>

extern const __declspec(selectany) u16 kSwitchAmp[101] = {
    0, 514, 775, 921, 1096, 1303, 1550, 1843, 2192, 2606, 3100, 3686, 4383, 5213, 6199, 7372,
    7698, 8039, 8395, 8767, 9155, 9560, 9984, 10426, 10887, 11369, 11873, 12398, 12947, 13520,
    14119, 14744, 15067, 15397, 15734, 16079, 16431, 16790, 17158, 17534, 17918, 18310, 18711,
    19121, 19540, 19967, 20405, 20851, 21308, 21775, 22251, 22739, 23236, 23745, 24265, 24797,
    25340, 25894, 26462, 27041, 27633, 28238, 28856, 29488, 30134, 30794, 31468, 32157, 32861,
    33581, 34316, 35068, 35836, 36620, 37422, 38242, 39079, 39935, 40809, 41703, 42616, 43549,
    44503, 45477, 46473, 47491, 48531, 49593, 50679, 51789, 52923, 54082, 55266, 56476, 57713,
    58977, 60268, 61588, 62936, 64315, 65535
};

static inline u8 SwitchRumble_Step(u16 amp) {
    u8 i = 0u;
    while (i < 100u && amp > kSwitchAmp[i]) ++i;
    return i;
}

// 8 bytes: actuador izquierdo y derecho con la misma orden. low = motor grande
// (izquierdo) y high = motor pequeno (derecho).
static inline void SwitchRumble_Encode(u16 low, u16 high, u8 out[8]) {
    if (low == 0u && high == 0u) {
        out[0] = 0x00u; out[1] = 0x01u; out[2] = 0x40u; out[3] = 0x40u;
    } else {
        const u8 hi = SwitchRumble_Step(high);
        const u8 lo = SwitchRumble_Step(low);
        out[0] = 0x74u;                                      // frecuencia alta 0x0074
        out[1] = static_cast<u8>(hi * 2u);
        out[2] = static_cast<u8>(0x3Du | ((lo & 1u) << 7));  // frecuencia baja 0x3D
        out[3] = static_cast<u8>(0x40u + (lo >> 1));
    }
    memcpy(out + 4, out, 4);
}
