// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// #53: longitud (wLength) con la que el USBD del kernel 17559 pide el descriptor de
// configuracion. El dongle ShanWan 2563:0555 no contesta a los 0x150 bytes del kernel y si a
// longitudes menores. El primer intento queda igual; los tres reintentos, que hoy repiten lo
// mismo, piden 0xFF, 0x40 y 0x22.
//
// Analisis, direcciones y codigo del autor del #53 (shakyitunes), que lo aplico a mano por Xbdm
// en su Trinity y jugo con el mando. Vale para cualquier aparato USB que falle al primer
// intento, asi que va apagado: usbd_cfglen_patch=1 en config.ini.

#include <stdint.h>

struct UsbdCfgLenPolicy {
    static const uint32_t kKernelVersion = 17559u;
    static const uint32_t kSetupLenAddress = 0x800D76ACu;   // li r6,0x5001 (0x150 en little-endian)
    static const uint32_t kSetupLenOpcode = 0x38C05001u;
    static const uint32_t kTransferLenAddress = 0x800D76C0u; // li r9,0x150
    static const uint32_t kTransferLenOpcode = 0x39200150u;
    static const uint32_t kCaveAddress = 0x80161120u;       // relleno a cero al final del .text
    static const int kCaveWords = 14;

    static const uint32_t* Cave() {
        static const uint32_t k[kCaveWords] = {
            0x881F027Bu,    // lbz    r0,0x27B(r31)   reintentos que quedan: 4, 3, 2, 1
            0x28000004u,    // cmplwi r0,4
            0x38C05001u,    // li     r6,0x5001
            0x41820028u,    // beq    fin
            0x28000003u,    // cmplwi r0,3
            0x38C0FF00u,    // li     r6,-0x100
            0x4182001Cu,    // beq    fin
            0x28000002u,    // cmplwi r0,2
            0x38C04000u,    // li     r6,0x4000
            0x41820010u,    // beq    fin
            0x38C02200u,    // li     r6,0x2200
            0x60000000u, 0x60000000u,
            0x4BF7655Cu     // fin: b 0x800D76B0
        };
        return k;
    }

    static uint32_t Branch(uint32_t from, uint32_t to) { return 0x48000000u | ((to - from) & 0x03FFFFFCu); }

    static bool OpcodesMatch(uint32_t setupLenOpcode, uint32_t transferLenOpcode) {
        return setupLenOpcode == kSetupLenOpcode && transferLenOpcode == kTransferLenOpcode;
    }

    // Se escribe solo con el kernel exacto, las dos instrucciones exactas y el hueco vacio.
    static bool CanInstall(uint32_t build, uint32_t setupOp, uint32_t transferOp, const uint32_t* cave) {
        if (build != kKernelVersion || !OpcodesMatch(setupOp, transferOp)) return false;
        for (int i = 0; i < kCaveWords; ++i) {
            if (cave[i] != 0u) return false;
        }
        return true;
    }
};
