// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// ---------------------------------------------------------------------------
// Fase 6: clasificador de perifericos HID (mando, guitarra, bateria, volante,
// pedales). Logica pura sobre el descriptor ya parseado; se prueba en host.
// Regla: ante la duda, GAMEPAD (lo mismo que antes de la fase 6).
//
// Fuentes de los VID:PID (solo hechos; no se copia codigo):
//  - SDL (licencia zlib), src/joystick/SDL_joystick.c: listas
//    initial_wheel_devices, initial_guitar_devices e initial_drum_devices.
//  - PlasticBand de TheNathannator (documentacion CC BY-SA 4.0): instrumentos
//    PS3/Wii 12BA:0100/0120/0200/0210 y 1BAD:0004/0005/3010/3110.
// Se excluyen los modelos XInput (no se reclaman), los de Microsoft, los
// "wheelpad" y Guitar Hero Live (12BA:074B, otro formato sin probar).
// ---------------------------------------------------------------------------

#include "hid_parse.h"

enum HidDevClass {
    HID_CLASS_GAMEPAD = 0,
    HID_CLASS_GUITAR  = 1,
    HID_CLASS_DRUMS   = 2,
    HID_CLASS_WHEEL   = 3,
    HID_CLASS_PEDALS  = 4,
    HID_CLASS_COUNT   = 5
};

// Subtipos XInput (valores de XINPUT_DEVSUBTYPE_*).
static const u8 HID_XSUBTYPE_GAMEPAD  = 0x01u;
static const u8 HID_XSUBTYPE_WHEEL    = 0x02u;
static const u8 HID_XSUBTYPE_GUITAR   = 0x06u;
static const u8 HID_XSUBTYPE_DRUM_KIT = 0x08u;

struct HidClassKnown {
    u16 vid;
    u16 pid;
    u8  cls;
};

static inline u8 HidClass_Known(u16 vid, u16 pid) {
    static const HidClassKnown kKnown[] = {
        { 0x12BAu, 0x0100u, HID_CLASS_GUITAR }, { 0x12BAu, 0x0200u, HID_CLASS_GUITAR },
        { 0x1BADu, 0x0004u, HID_CLASS_GUITAR }, { 0x1BADu, 0x3010u, HID_CLASS_GUITAR },
        { 0x12BAu, 0x0120u, HID_CLASS_DRUMS },  { 0x12BAu, 0x0210u, HID_CLASS_DRUMS },
        { 0x12BAu, 0x0218u, HID_CLASS_DRUMS },  { 0x1BADu, 0x0005u, HID_CLASS_DRUMS },
        { 0x1BADu, 0x3110u, HID_CLASS_DRUMS },  { 0x1BADu, 0x3138u, HID_CLASS_DRUMS },
        // Volantes (lista de SDL)
        { 0x0079u, 0x1864u, HID_CLASS_WHEEL }, { 0x11FFu, 0x0511u, HID_CLASS_WHEEL },
        { 0x044Fu, 0xB655u, HID_CLASS_WHEEL }, { 0x044Fu, 0xB65Du, HID_CLASS_WHEEL },
        { 0x044Fu, 0xB65Eu, HID_CLASS_WHEEL }, { 0x044Fu, 0xB664u, HID_CLASS_WHEEL },
        { 0x044Fu, 0xB669u, HID_CLASS_WHEEL }, { 0x044Fu, 0xB66Du, HID_CLASS_WHEEL },
        { 0x044Fu, 0xB66Eu, HID_CLASS_WHEEL }, { 0x044Fu, 0xB66Fu, HID_CLASS_WHEEL },
        { 0x044Fu, 0xB677u, HID_CLASS_WHEEL }, { 0x044Fu, 0xB67Fu, HID_CLASS_WHEEL },
        { 0x044Fu, 0xB691u, HID_CLASS_WHEEL }, { 0x044Fu, 0xB692u, HID_CLASS_WHEEL },
        { 0x044Fu, 0xB696u, HID_CLASS_WHEEL }, { 0x046Du, 0xC24Fu, HID_CLASS_WHEEL },
        { 0x046Du, 0xC260u, HID_CLASS_WHEEL }, { 0x046Du, 0xC261u, HID_CLASS_WHEEL },
        { 0x046Du, 0xC262u, HID_CLASS_WHEEL }, { 0x046Du, 0xC266u, HID_CLASS_WHEEL },
        { 0x046Du, 0xC267u, HID_CLASS_WHEEL }, { 0x046Du, 0xC268u, HID_CLASS_WHEEL },
        { 0x046Du, 0xC269u, HID_CLASS_WHEEL }, { 0x046Du, 0xC26Du, HID_CLASS_WHEEL },
        { 0x046Du, 0xC26Eu, HID_CLASS_WHEEL }, { 0x046Du, 0xC272u, HID_CLASS_WHEEL },
        { 0x046Du, 0xC294u, HID_CLASS_WHEEL }, { 0x046Du, 0xC295u, HID_CLASS_WHEEL },
        { 0x046Du, 0xC298u, HID_CLASS_WHEEL }, { 0x046Du, 0xC299u, HID_CLASS_WHEEL },
        { 0x046Du, 0xC29Au, HID_CLASS_WHEEL }, { 0x046Du, 0xC29Bu, HID_CLASS_WHEEL },
        { 0x046Du, 0xCA03u, HID_CLASS_WHEEL }, { 0x0483u, 0x0522u, HID_CLASS_WHEEL },
        { 0x0483u, 0xA355u, HID_CLASS_WHEEL }, { 0x0583u, 0xA133u, HID_CLASS_WHEEL },
        { 0x0583u, 0xA202u, HID_CLASS_WHEEL }, { 0x0583u, 0xB002u, HID_CLASS_WHEEL },
        { 0x0583u, 0xB005u, HID_CLASS_WHEEL }, { 0x0583u, 0xB008u, HID_CLASS_WHEEL },
        { 0x0583u, 0xB009u, HID_CLASS_WHEEL }, { 0x0583u, 0xB018u, HID_CLASS_WHEEL },
        { 0x0EB7u, 0x0001u, HID_CLASS_WHEEL }, { 0x0EB7u, 0x0004u, HID_CLASS_WHEEL },
        { 0x0EB7u, 0x0005u, HID_CLASS_WHEEL }, { 0x0EB7u, 0x0006u, HID_CLASS_WHEEL },
        { 0x0EB7u, 0x0007u, HID_CLASS_WHEEL }, { 0x0EB7u, 0x0011u, HID_CLASS_WHEEL },
        { 0x0EB7u, 0x0020u, HID_CLASS_WHEEL }, { 0x0EB7u, 0x0197u, HID_CLASS_WHEEL },
        { 0x0EB7u, 0x038Eu, HID_CLASS_WHEEL }, { 0x0EB7u, 0x0E03u, HID_CLASS_WHEEL },
        { 0x1209u, 0xFFB0u, HID_CLASS_WHEEL }, { 0x16D0u, 0x0D5Au, HID_CLASS_WHEEL },
        { 0x16D0u, 0x0D5Fu, HID_CLASS_WHEEL }, { 0x16D0u, 0x0D60u, HID_CLASS_WHEEL },
        { 0x16D0u, 0x0D61u, HID_CLASS_WHEEL }, { 0x2433u, 0xF300u, HID_CLASS_WHEEL },
        { 0x2433u, 0xF301u, HID_CLASS_WHEEL }, { 0x2433u, 0xF303u, HID_CLASS_WHEEL },
        { 0x2433u, 0xF306u, HID_CLASS_WHEEL }, { 0x3416u, 0x0301u, HID_CLASS_WHEEL },
        { 0x3416u, 0x0302u, HID_CLASS_WHEEL }, { 0x346Eu, 0x0000u, HID_CLASS_WHEEL },
        { 0x346Eu, 0x0002u, HID_CLASS_WHEEL }, { 0x346Eu, 0x0004u, HID_CLASS_WHEEL },
        { 0x346Eu, 0x0005u, HID_CLASS_WHEEL }, { 0x346Eu, 0x0006u, HID_CLASS_WHEEL },
        { 0x36E6u, 0x400Fu, HID_CLASS_WHEEL }
    };
    const int count = static_cast<int>(sizeof(kKnown) / sizeof(kKnown[0]));
    for (int i = 0; i < count; ++i) {
        if (kKnown[i].vid == vid && kKnown[i].pid == pid) return kKnown[i].cls;
    }
    return HID_CLASS_GAMEPAD;
}

static inline u8 HidClass_Detect(const HidDeviceInfo& info) {
    // Familias con decodificador propio (PS3/PS4/PS5/Switch/GameCube/Xbox/Wii/
    // Flydigi/Steam) y mandos de Sony, Microsoft y Nintendo: como siempre.
    if (info.family != HID_FAMILY_GENERIC) return HID_CLASS_GAMEPAD;
    if (info.vid == 0x054Cu || info.vid == 0x045Eu || info.vid == 0x057Eu) return HID_CLASS_GAMEPAD;
    if (info.kind == HID_KIND_KEYBOARD || info.kind == HID_KIND_MOUSE) return HID_CLASS_GAMEPAD;
    const u8 known = HidClass_Known(info.vid, info.pid);
    if (known != HID_CLASS_GAMEPAD) return known;

    // Por descriptor solo cuenta una coleccion de aplicacion de mando: Generic
    // Desktop Joystick/Game Pad/Multi-axis, o la pagina Simulation.
    const bool padApp = info.appPage == 0x02u ||
        (info.appPage == 0x01u && (info.appUsage == 0x04u || info.appUsage == 0x05u || info.appUsage == 0x08u));
    if (!padApp) return HID_CLASS_GAMEPAD;

    bool x = false, y = false, z = false, rx = false, ry = false, rz = false;
    bool hat = false, button = false;
    bool steering = false, pedal = false;
    for (int i = 0; i < info.fieldCount && i < HID_MAX_FIELDS; ++i) {
        const HidField& f = info.fields[i];
        if (f.reportType != 0 || (f.flags & HID_FIELD_CONSTANT)) continue;
        if (f.usagePage == 0x09u) {
            button = true;
        } else if (f.usagePage == 0x01u) {
            if (f.usage == 0x30u) x = true;
            else if (f.usage == 0x31u) y = true;
            else if (f.usage == 0x32u) z = true;
            else if (f.usage == 0x33u) rx = true;
            else if (f.usage == 0x34u) ry = true;
            else if (f.usage == 0x35u) rz = true;
            else if (f.usage == 0x39u) hat = true;
        } else if (f.usagePage == 0x02u) {
            if (f.usage == 0xC8u) steering = true;
            else if (f.usage == 0xC4u || f.usage == 0xC5u || f.usage == 0xC6u) pedal = true;
        }
    }
    // Volante: Steering declarado y sin la forma de un mando de dos sticks.
    const bool twoSticks = x && y && ((z && rz) || (rx && ry));
    if (steering && !twoSticks) return HID_CLASS_WHEEL;
    // Pedales sueltos: solo controles de simulacion, nada de un mando. Los
    // mandos Android declaran Brake/Accelerator como gatillos, pero ademas
    // tienen botones y sticks.
    if (pedal && !steering && !button && !hat && !x && !y && !rx && !ry) return HID_CLASS_PEDALS;
    return HID_CLASS_GAMEPAD;
}

// El modo guitarra global gana. Los pedales no tienen subtipo propio.
static inline u8 HidClass_XinputSubtype(u8 cls, bool globalGuitar) {
    if (globalGuitar || cls == HID_CLASS_GUITAR) return HID_XSUBTYPE_GUITAR;
    if (cls == HID_CLASS_WHEEL) return HID_XSUBTYPE_WHEEL;
    if (cls == HID_CLASS_DRUMS) return HID_XSUBTYPE_DRUM_KIT;
    return HID_XSUBTYPE_GAMEPAD;
}
