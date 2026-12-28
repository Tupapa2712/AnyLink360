// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "hid_parse.h"

// ---------------------------------------------------------------------------
// Identificacion de la familia de mando para dibujar su layout en el Manager.
//
// Se basa en VID/PID (fuente mas fiable) y, como respaldo, en la marca/modelo
// que el plugin ya resolvio por perfil. No se adivina por el nombre comercial.
// Es codigo puro (sin XDK/USBD), por lo que se puede probar en host.
//
// Los disenos 2D del Manager son siluetas propias inspiradas en los diagramas
// oficiales de cada mando (posicion de sticks, cruceta, botones y gatillos).
// ---------------------------------------------------------------------------

enum PadDiagramLayout {
    PAD_LAYOUT_XBOX360 = 0,
    PAD_LAYOUT_XBOXONE,          // Xbox One / Series X|S
    PAD_LAYOUT_PLAYSTATION,      // PS1 / PS2 / PS3 (DualShock)
    PAD_LAYOUT_PLAYSTATION4,     // DualShock 4
    PAD_LAYOUT_PLAYSTATION5,     // DualSense
    PAD_LAYOUT_SWITCH,           // Switch Pro / Joy-Con
    PAD_LAYOUT_GAMECUBE,
    PAD_LAYOUT_NINTENDO_CLASSIC, // Wii Classic / Wii U Pro
    PAD_LAYOUT_N64,
    PAD_LAYOUT_WIIMOTE,          // Wii Remote + Nunchuk
    PAD_LAYOUT_GENERIC,
    PAD_LAYOUT_COUNT,
    PAD_LAYOUT_XBOX = PAD_LAYOUT_XBOX360 // alias legacy
};

inline PadDiagramLayout ControllerLayout_FromDevice(u16 vid, u16 pid, u8 brand, u8 model,
                                                   u8 protocol = HID_PROTO_GENERIC) {
    // 1) El protocolo/familia detectado manda: un GameSir en modo DS4 debe
    //    verse como PlayStation aunque su VID/PID sea GameSir.
    switch (protocol) {
        case HID_PROTO_PS3:   return PAD_LAYOUT_PLAYSTATION;
        case HID_PROTO_PS4:   return PAD_LAYOUT_PLAYSTATION4;
        case HID_PROTO_PS5:   return PAD_LAYOUT_PLAYSTATION5;
        case HID_PROTO_SWITCH:return PAD_LAYOUT_SWITCH;
        case HID_PROTO_XINPUT:return PAD_LAYOUT_XBOX360;
        case HID_PROTO_GIP:   return PAD_LAYOUT_XBOXONE;
        default: break;
    }

    // 2) VID/PID concretos (Sony / Nintendo / Microsoft).
    if (vid == 0x054Cu) { // Sony
        if (pid == 0x0CE6u || pid == 0x0DF2u) return PAD_LAYOUT_PLAYSTATION5;
        if (pid == 0x05C4u || pid == 0x09CCu || pid == 0x0BA0u) return PAD_LAYOUT_PLAYSTATION4;
        return PAD_LAYOUT_PLAYSTATION; // DS1/DS2/DS3 y adaptadores
    }
    if (vid == 0x057Eu) { // Nintendo
        if (pid == 0x0337u) return PAD_LAYOUT_GAMECUBE;      // adaptador GC
        if (pid == 0x0330u) return PAD_LAYOUT_NINTENDO_CLASSIC; // Wii U Pro
        if (pid == 0x0306u) return PAD_LAYOUT_NINTENDO_CLASSIC; // Wii Classic
        return PAD_LAYOUT_SWITCH;                            // Pro / Joy-Con
    }
    if (vid == 0x045Eu) { // Microsoft
        if (pid == 0x028Eu || pid == 0x028Fu || pid == 0x0719u || pid == 0x02D1u) {
            return PAD_LAYOUT_XBOX360;
        }
        return PAD_LAYOUT_XBOXONE;
    }

    // 3) Marca/modelo resueltos por el perfil del plugin.
    if (brand == HID_BRAND_SONY) {
        if (model == HID_MODEL_PS5_DUALSENSE) return PAD_LAYOUT_PLAYSTATION5;
        if (model == HID_MODEL_PS4_DS4)       return PAD_LAYOUT_PLAYSTATION4;
        return PAD_LAYOUT_PLAYSTATION;
    }
    if (brand == HID_BRAND_MICROSOFT) {
        if (model == HID_MODEL_XBOX360_WIRED || model == HID_MODEL_XBOX360_WIRELESS) {
            return PAD_LAYOUT_XBOX360;
        }
        return PAD_LAYOUT_XBOXONE;
    }
    if (brand == HID_BRAND_NINTENDO) {
        if (model == HID_MODEL_GAMECUBE) return PAD_LAYOUT_GAMECUBE;
        if (model == HID_MODEL_WII_CLASSIC || model == HID_MODEL_WIIU_PRO) {
            return PAD_LAYOUT_NINTENDO_CLASSIC;
        }
        return PAD_LAYOUT_SWITCH;
    }

    // 4) Modelo aunque la marca no sea concluyente.
    switch (model) {
        case HID_MODEL_PS3_DS3:          return PAD_LAYOUT_PLAYSTATION;
        case HID_MODEL_PS4_DS4:          return PAD_LAYOUT_PLAYSTATION4;
        case HID_MODEL_PS5_DUALSENSE:    return PAD_LAYOUT_PLAYSTATION5;
        case HID_MODEL_PS_CLASSIC:       return PAD_LAYOUT_PLAYSTATION;
        case HID_MODEL_PS2_ADAPTER:      return PAD_LAYOUT_PLAYSTATION;
        case HID_MODEL_XBOX360_WIRED:
        case HID_MODEL_XBOX360_WIRELESS: return PAD_LAYOUT_XBOX360;
        case HID_MODEL_XBOX_CLASSIC:     return PAD_LAYOUT_XBOX360;
        case HID_MODEL_XBOX_ONE:
        case HID_MODEL_XBOX_SERIES:      return PAD_LAYOUT_XBOXONE;
        case HID_MODEL_SWITCH_PRO:
        case HID_MODEL_JOYCON:           return PAD_LAYOUT_SWITCH;
        case HID_MODEL_GAMECUBE:         return PAD_LAYOUT_GAMECUBE;
        case HID_MODEL_WII_REMOTE:       return PAD_LAYOUT_WIIMOTE;
        case HID_MODEL_WII_CLASSIC:
        case HID_MODEL_WIIU_PRO:         return PAD_LAYOUT_NINTENDO_CLASSIC;
        default: break;
    }
    return PAD_LAYOUT_GENERIC;
}

inline const char* ControllerLayout_Name(PadDiagramLayout l) {
    switch (l) {
        case PAD_LAYOUT_XBOX360:          return "XBOX 360";
        case PAD_LAYOUT_XBOXONE:          return "XBOX ONE / SERIES";
        case PAD_LAYOUT_PLAYSTATION:      return "PLAYSTATION 1-3";
        case PAD_LAYOUT_PLAYSTATION4:     return "PLAYSTATION 4";
        case PAD_LAYOUT_PLAYSTATION5:     return "PLAYSTATION 5";
        case PAD_LAYOUT_SWITCH:           return "NINTENDO SWITCH";
        case PAD_LAYOUT_GAMECUBE:         return "GAMECUBE";
        case PAD_LAYOUT_NINTENDO_CLASSIC: return "WII CLASSIC / WII U PRO";
        case PAD_LAYOUT_N64:              return "NINTENDO 64";
        case PAD_LAYOUT_WIIMOTE:          return "WII REMOTE + NUNCHUK";
        default:                          return "GENERIC HID";
    }
}

inline const char* ControllerLayout_ShortName(PadDiagramLayout l) {
    switch (l) {
        case PAD_LAYOUT_XBOX360:          return "XBOX 360";
        case PAD_LAYOUT_XBOXONE:          return "XBOX ONE";
        case PAD_LAYOUT_PLAYSTATION:      return "PS1-3";
        case PAD_LAYOUT_PLAYSTATION4:     return "PS4";
        case PAD_LAYOUT_PLAYSTATION5:     return "PS5";
        case PAD_LAYOUT_SWITCH:           return "SWITCH";
        case PAD_LAYOUT_GAMECUBE:         return "GAMECUBE";
        case PAD_LAYOUT_NINTENDO_CLASSIC: return "WII CLASSIC";
        case PAD_LAYOUT_N64:              return "N64";
        case PAD_LAYOUT_WIIMOTE:          return "WII REMOTE";
        default:                          return "GENERIC";
    }
}
