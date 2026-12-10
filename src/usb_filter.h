#pragma once

#include "bt_chipset_db.h"

// ---------------------------------------------------------------------------
// Filtro de reclamacion USB, portable y testeable en host.
//
// Objetivo de seguridad:
//  - Nunca reclamar Wi-Fi, Kinect, mandos Xbox 360 nativos ni PIDs 0x045E
//    desconocidos.
//  - Nunca reclamar almacenamiento (0x08), hubs (0x09), audio (0x01) ni HCI
//    Bluetooth (0xE0).
//  - HID de mando conocido si; HID generico solo opt-in; teclado/raton solo
//    opt-in explicito.
//  - GIP (Xbox One/Series) solo con lista blanca de PID.
// ---------------------------------------------------------------------------

bool UsbFilter_IsKnownGamepadVid(u16 vid);

bool UsbFilter_ShouldClaim(
    u16 vid, u16 pid,
    u8 devClass,
    u8 ifClass, u8 ifSubClass, u8 ifProtocol, u8 ifNumber,
    bool genericMode,
    bool keyboardMouse,
    bool isNotedAudio,
    bool usbdSecPatchActive);
