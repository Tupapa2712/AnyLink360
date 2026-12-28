// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// Estado propio de los mandos de Wii y GameCube, antes de traducirlo a mando de 360.
// Lo usan los perfiles de emulador (pad_modes.cpp) y la API nativa (docs\API_EMULADORES.md).

#include "hid_parse.h"

enum NativeKind { NATIVE_NONE = 0, NATIVE_WII = 1, NATIVE_WIIU_PRO = 2, NATIVE_GAMECUBE = 3 };

enum WiiExtType {
    WII_EXT_PENDING = 0,    // aun sin identificar
    WII_EXT_NONE,
    WII_EXT_NUNCHUK,
    WII_EXT_CLASSIC,
    WII_EXT_CLASSIC_PRO,
    WII_EXT_WIIU_PRO,
    WII_EXT_OTHER           // conectada pero sin decodificador: se ignora
};

// Bits de NativePad.buttons. Los 11 primeros son del Wii Remote; el resto, de la
// extension, del Wii U Pro o del mando de GameCube.
enum NativeButton {
    NB_WM_UP = 0, NB_WM_DOWN, NB_WM_LEFT, NB_WM_RIGHT, NB_WM_A, NB_WM_B, NB_WM_1, NB_WM_2,
    NB_WM_MINUS, NB_WM_PLUS, NB_WM_HOME,
    NB_UP, NB_DOWN, NB_LEFT, NB_RIGHT, NB_A, NB_B, NB_X, NB_Y, NB_MINUS, NB_PLUS, NB_HOME,
    NB_L, NB_R, NB_ZL, NB_ZR, NB_L3, NB_R3, NB_C, NB_Z,
    NB_COUNT
};
#define NB_BIT(n) (1u << (n))

enum NativeFlags {
    NATIVE_HAS_ACCEL = 1, NATIVE_HAS_EXT_ACCEL = 2, NATIVE_ACCEL_CALIBRATED = 4,
    NATIVE_WIRELESS = 8, NATIVE_EXT_ACCEL_CALIBRATED = 16
};

struct NativePad {
    u8 kind;          // NativeKind
    u8 ext;           // WiiExtType
    u8 battery;       // 0..100, 0xFF = no se sabe
    u8 flags;         // NativeFlags
    u32 buttons;
    short lx, ly, rx, ry;   // -32767..32767, Y positiva hacia arriba
    u8 lt, rt;
    u16 accelRaw[3];        // 10 bits
    u16 extAccelRaw[3];
    short accelMg[3];       // milesimas de g
    short extAccelMg[3];
};
